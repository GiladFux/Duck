#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "HAL/IConsoleManager.h"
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
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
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
			// Feet on the ground: the land is not level everywhere.
			FHitResult Ground;
			if (World->LineTraceSingleByObjectType(Ground, Location + FVector(0., 0., 400.), Location - FVector(0., 0., 600.), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				Enemy->SetActorLocation(Ground.ImpactPoint + FVector(0., 0., Enemy->GetDefaultHalfHeight() + 2.));
			}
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

	// The same ground every time, as in Duck.HeroKits. A random start has a hill or a rock in the way now and then.
	IConsoleVariable* Layout = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.LayoutSeed"));
	if (Layout) Layout->Set(32);

	// Start a clean single-player run on Class 0 (Aegis, Melee) and suppress ambient spawns.
	Mode->StartSinglePlayerRun(0);
	if (Layout) Layout->Set(0);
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
			TEXT("HourglassPearl"),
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
		TestTrue(TEXT("Order-independent SlowFraction"), FMath::IsNearlyEqual(Reverse.SlowFraction, Forward.SlowFraction, 0.0001f));
		TestTrue(TEXT("Order-independent WeaponShotScale"), Forward.WeaponShotScale > 0.f && FMath::IsNearlyEqual(Reverse.WeaponShotScale, Forward.WeaponShotScale, 0.0001f));

		TestEqual(TEXT("Order-independent bHasWaveTrigger"), Reverse.bHasWaveTrigger, Forward.bHasWaveTrigger);
		TestEqual(TEXT("Order-independent bHasDashTrigger"), Reverse.bHasDashTrigger, Forward.bHasDashTrigger);
		TestEqual(TEXT("Order-independent bHasOrbitalTrigger"), Reverse.bHasOrbitalTrigger, Forward.bHasOrbitalTrigger);
		TestEqual(TEXT("Order-independent bHasBackstabTrigger"), Reverse.bHasBackstabTrigger, Forward.bHasBackstabTrigger);
		TestEqual(TEXT("Order-independent bHasAerialTrigger"), Reverse.bHasAerialTrigger, Forward.bHasAerialTrigger);
		TestEqual(TEXT("Order-independent bHasCritTrigger"), Reverse.bHasCritTrigger, Forward.bHasCritTrigger);

		TestEqual(TEXT("Order-independent HasAnyTrigger"), Reverse.HasAnyTrigger(), Forward.HasAnyTrigger());
		TestEqual(TEXT("Order-independent HasAnyModifier"), Reverse.HasAnyModifier(), Forward.HasAnyModifier());
		TestTrue(TEXT("Full combo activates triggers and modifiers"), Forward.HasAnyTrigger() && Forward.HasAnyModifier());

		Relics->ClearRelics();
	}

	// =========================================================================
	// 2. Stacking Evolution (KingfisherBeak, CometFletching, PhantomFeather, AetherPrism)
	// =========================================================================
	{
		// Bonuses that apply to everything the hero does: first copy and each further copy
		for (const auto& [Id, Step] : TArray<TPair<FName, float>>{
			{TEXT("EvergreenBonsai"), 0.2f}, {TEXT("BrassSpyglass"), 0.2f}, {TEXT("DownyNest"), 0.66f}, {TEXT("GoldenYolk"), 0.3f}})
		{
			Relics->ClearRelics();
			for (int32 Copies = 1; Copies <= 3; ++Copies)
			{
				AddById(Id, 1);
				const float Scales[] = {Relics->GetDurationScale(), Relics->GetAreaScale(), Relics->GetRegenScale(), Relics->GetHealingScale()};
				const FName Owners[] = {TEXT("EvergreenBonsai"), TEXT("BrassSpyglass"), TEXT("DownyNest"), TEXT("GoldenYolk")};
				for (int32 I = 0; I < UE_ARRAY_COUNT(Scales); ++I)
				{
					TestEqual(FString::Printf(TEXT("%s x%d scale %d"), *Id.ToString(), Copies, I), Scales[I], Owners[I] == Id ? 1.f + Step * Copies : 1.f, 0.0001f);
				}
			}
		}

		// KingfisherBeak: 1 pierce per copy, cap 5, and +25% shot speed per copy, cap +200%
		Relics->ClearRelics();
		for (int32 Copies = 1; Copies <= 6; ++Copies)
		{
			AddById(TEXT("KingfisherBeak"), 1);
			TestEqual(FString::Printf(TEXT("KingfisherBeak x%d PierceCount"), Copies), Relics->GetSynergyProfile().PierceCount, FMath::Min(Copies, 5));
			TestEqual(FString::Printf(TEXT("KingfisherBeak x%d SpeedMultiplier"), Copies), Relics->GetSynergyProfile().SpeedMultiplier, 1.f + FMath::Min(Copies * 0.25f, 2.f));
		}

		// CometFletching (Giantsbane Arrow): +15% damage per copy to big foes. PhantomFeather: jumps 20% higher per copy, at most twice as high
		Relics->ClearRelics();
		for (int32 Copies = 1; Copies <= 5; ++Copies)
		{
			AddById(TEXT("CometFletching"), 1);
			TestEqual(FString::Printf(TEXT("CometFletching x%d damage to big foes"), Copies), Relics->GetBigFoeScale(), 1.f + Copies * 0.15f, 0.0001f);
			TestEqual(TEXT("It leaves shots alone"), Relics->GetSynergyProfile().SpeedMultiplier, 1.f);
		}
		Relics->ClearRelics();
		TestEqual(TEXT("Jumps are normal without the feather"), UDuckRelicComponent::GetJumpSpeedScale(Hero), 1.f);
		for (int32 Copies = 1; Copies <= 6; ++Copies)
		{
			AddById(TEXT("PhantomFeather"), 1);
			TestEqual(FString::Printf(TEXT("PhantomFeather x%d jump height"), Copies), FMath::Square(UDuckRelicComponent::GetJumpSpeedScale(Hero)), FMath::Min(1.f + Copies * 0.2f, 2.f), 0.0001f);
		}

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
		TestEqual(TEXT("HourglassPearl x3 still fires 2 shots"), Relics->GetSynergyProfile().WaveCount, 2);
		TestTrue(TEXT("HourglassPearl x3 damage is linear"), FMath::IsNearlyEqual(Relics->GetSynergyProfile().WaveDamageScale, 2.25f, 0.0001f));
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
			TestTrue(TEXT("RiptideComb adds no slow"), FMath::IsNearlyZero(P.SlowFraction));
		}
		Relics->ClearRelics();

		AddById(TEXT("GlassCrown"), 1);
		{
			const FDuckSynergyProfile P = Relics->GetSynergyProfile();
			TestEqual(TEXT("GlassCrown no longer splits shots"), P.SplitCount, 0);
			TestTrue(TEXT("GlassCrown adds no SizeMultiplier"), FMath::IsNearlyEqual(P.SizeMultiplier, 1.f, 0.0001f));
		}
		Relics->ClearRelics();

		AddById(TEXT("FoxMask"), 2);
		TestEqual(TEXT("FoxMask no longer pierces"), Relics->GetSynergyProfile().PierceCount, 0);
		Relics->ClearRelics();

		AddById(TEXT("BriarMirror"), 3);
		TestEqual(TEXT("BriarMirror x3 still splits in 2"), Relics->GetSynergyProfile().SplitCount, 2);
		TestTrue(TEXT("BriarMirror x3 split damage"), FMath::IsNearlyEqual(Relics->GetSynergyProfile().SplitDamage, 1.65f, 0.0001f));
		Relics->ClearRelics();

		AddById(TEXT("GlacialHeart"), 2);
		TestTrue(TEXT("GlacialHeart x2 slows by 45%"), FMath::IsNearlyEqual(Relics->GetSynergyProfile().SlowFraction, 0.45f, 0.0001f));
		AddById(TEXT("GlacialHeart"), 10);
		TestTrue(TEXT("GlacialHeart slow caps at 80%"), FMath::IsNearlyEqual(Relics->GetSynergyProfile().SlowFraction, 0.8f, 0.0001f));
		Relics->ClearRelics();

		const float BaseSpeed = PS->GetSelectedClass()->BaseMoveSpeed;
		const float SpeedBefore = PS->GetDuckAttributeSet()->GetMoveSpeed();
		AddById(TEXT("WindrunnerBell"), 2);
		TestTrue(TEXT("WindrunnerBell x2 adds 30% of base move speed"),
			FMath::IsNearlyEqual(PS->GetDuckAttributeSet()->GetMoveSpeed(), SpeedBefore + BaseSpeed * 0.3f, 0.1f));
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
			{TEXT("HourglassPearl"), 2}, {TEXT("GlacialHeart"), 1}, {TEXT("BriarMirror"), 1}, {TEXT("KingfisherBeak"), 1}})
		{
			if (UDuckRelicData* Data = FindRelic(Reg, Pair.Key)) RelicComp->AddRelic(Data, Pair.Value);
		}

		const FVector Forward = Pawn->GetActorForwardVector().GetSafeNormal2D();
		Controller->SetControlRotation(FRotator(-8.f, Forward.Rotation().Yaw, 0.f));
		SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Forward * 700.f, 5000.f);
		SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Forward * 950.f + Pawn->GetActorRightVector() * 140.f, 5000.f);

		// Fire 4 real melee primary swings on Aegis
		for (int32 Swing = 0; Swing < 4; ++Swing)
		{
			DuckASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Primary));
			DuckASC->AbilityInputTagPressed(DuckTags::Ability_Primary);
			DuckASC->AbilityInputTagReleased(DuckTags::Ability_Primary);
		}

		const TArray<ADuckProjectile*> Waves = CollectFriendlyProjectiles(Game);
		TestTrue(TEXT("Aegis 4th melee swing unleashes Crescent Waves"), Waves.Num() >= 2);
		for (const ADuckProjectile* Wave : Waves)
		{
			TestTrue(TEXT("Melee synergy wave uses CrescentWave style"), Wave->VisualStyle == EDuckProjectileStyle::CrescentWave);
			TestTrue(TEXT("Melee synergy wave inherits BriarMirror SplitCount >= 2"), Wave->SplitCount >= 2);
			TestTrue(TEXT("Melee synergy wave inherits KingfisherBeak speed"), Wave->MovementComp->InitialSpeed >= 2699.f);
			TestEqual(TEXT("Melee synergy wave carries the Pearl's coefficient"), Wave->ProcCoefficient, 0.3f);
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
		for (const FName& Id : {FName(TEXT("GaleFan")), FName(TEXT("KingfisherBeak")), FName(TEXT("VoltCoil")), FName(TEXT("SunfireLantern")), FName(TEXT("BriarMirror"))})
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
			TestTrue(TEXT("Ranged primary inherits Split >= 2"), Shot->SplitCount >= 2);
		}

		// Dash triggers a piercing Gale Fan crescent
		Pawn->LastDashDirection = Pawn->GetActorRightVector().GetSafeNormal2D();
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
				TestTrue(TEXT("Sideways dash still fires the crescent at the crosshair"),
					FVector::DotProduct(Proj->MovementComp->Velocity.GetSafeNormal(), Pawn->GetAimDirectionFromPoint(Proj->GetActorLocation())) > 0.99);
				TestTrue(TEXT("Dash wave inherits Split >= 2"), Proj->SplitCount >= 2);
				TestEqual(TEXT("Dash wave is a full hit"), Proj->ProcCoefficient, 1.f);
			}
		}
		TestEqual(TEXT("Strider dash spawns one Gale Fan crescent"), DashWaveCount, 1);
	}, 0.25f));
	QueueCapture(TEXT("ranged-dash.png"), 0.08f);

	// =========================================================================
	// 4. Orbitals and relic slow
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

		// Crits launch Aether Prism's share and never the Soul Chalice's.
		auto Crit = [&]()
		{
			FGameplayEventData Event;
			Event.EventTag = DuckTags::Event_Combat_OnCrit;
			Event.Instigator = Pawn;
			Event.Target = OrbTarget;
			DuckASC->HandleGameplayEvent(Event.EventTag, &Event);
			const int32 Fired = CollectFriendlyProjectiles(Game).Num();
			ClearProjectiles(Game);
			return Fired;
		};
		auto* Chalice = FindRelic(Reg, TEXT("SoulChalice"));
		RelicComp->ClearRelics();
		RelicComp->AddRelic(Chalice, 1);
		TestEqual(TEXT("Crits leave Soul Chalice prisms in orbit"), Crit(), 0);
		TestEqual(TEXT("Soul Chalice keeps both prisms"), RelicComp->GetReadyOrbitalCount(), 2);
		FGameplayEventData Used;
		Used.EventTag = DuckTags::Event_Combat_OnAbilityUsed;
		Used.Instigator = Pawn;
		RelicComp->SetSuppressNextAbilityUsedOrbital(false);
		DuckASC->HandleGameplayEvent(Used.EventTag, &Used);
		TestEqual(TEXT("An ability launches both Soul Chalice prisms"), CollectFriendlyProjectiles(Game).Num(), 2);
		ClearProjectiles(Game);
		RelicComp->ClearRelics();
		RelicComp->AddRelic(Chalice, 1);
		RelicComp->AddRelic(FindRelic(Reg, TEXT("AetherPrism")), 1);
		TestEqual(TEXT("Both relics hold four prisms"), RelicComp->GetReadyOrbitalCount(), 4);
		TestEqual(TEXT("A crit launches two of the four"), Crit(), 2);
		TestEqual(TEXT("The next crit launches none"), Crit(), 0);
		RelicComp->ClearRelics();
		RelicComp->AddRelic(FindRelic(Reg, TEXT("AetherPrism")), 2);
		RelicComp->AddRelic(FindRelic(Reg, TEXT("GlacialHeart")), 1);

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
			TestEqual(TEXT("Orbital projectile carries 0.3"), Orb->ProcCoefficient, 0.3f);
			TestTrue(TEXT("Prisms cannot launch prisms"), Orb->ProcChain.Contains(TEXT("AetherPrism")));
		}
		ClearProjectiles(Game);

		OrbTarget->ApplyRelicSlow(0.f, 0.4f);
		TestFalse(TEXT("Zero slow does nothing"), OrbTarget->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		OrbTarget->ApplyRelicSlow(1.f, 0.4f);
		TestTrue(TEXT("Relic slow applies State_Chilled"), OrbTarget->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		ClearEnemies(Game);
	}, 0.1f));

	// Early Bird Whistle strikes again after a hit on a foe at full health.
	auto Early = MakeShared<TWeakObjectPtr<ADuckEnemyCharacter>>();
	auto WhistleHit = [this, WeakState, Early](const TCHAR* Label, float Coefficient, float ShieldAmount, bool bHeal, float ExpectedScale)
	{
		auto Before = MakeShared<float>(0.f);
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Early, Before, Coefficient, ShieldAmount, bHeal]()
		{
			UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
			auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
			auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
			APawn* Pawn = Controller ? Controller->GetPawn().Get() : nullptr;
			if (!TestTrue(TEXT("Whistle setup"), PlayerState && Pawn)) return;
			auto* DuckASC = PlayerState->GetDuckASC();
			DuckASC->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), -1.f);
			if (!Early->IsValid())
			{
				ClearEnemies(Game);
				// A frost field from the steps above would add its own damage.
				for (TActorIterator<ADuckHazardZone> It(Game); It; ++It) It->Destroy();
				const auto* Reg = UDuckContentRegistry::Get(Game);
				PlayerState->GetRelicComponent()->ClearRelics();
				PlayerState->GetRelicComponent()->AddRelic(FindRelic(Reg, TEXT("EarlyWhistle")), 1);
				*Early = SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 500.f, 1.e5f);
				if (!TestTrue(TEXT("Whistle target"), Early->IsValid())) return;
				Early->Get()->SetActorTickEnabled(false);
			}
			auto* FoeASC = Early->Get()->GetDuckASC();
			if (bHeal) FoeASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Early->Get()->GetDuckAttributeSet()->GetMaxHealth());
			FoeASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), ShieldAmount);
			*Before = Early->Get()->GetDuckAttributeSet()->GetHealth();
			DuckASC->ApplyDamageToTarget(Early->Get(), 0.f, 1.f, DuckTags::Damage_Physical, Coefficient);
		}, 0.1f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Early, Before, Label, ExpectedScale]()
		{
			UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
			auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
			auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
			if (!PlayerState || !Early->IsValid()) return;
			TestEqual(Label, *Before - Early->Get()->GetDuckAttributeSet()->GetHealth(), PlayerState->GetDuckAttributeSet()->GetAttackPower() * ExpectedScale, 1.1f);
		}, 0.4f));
	};
	WhistleHit(TEXT("A full-health foe takes the hit and 90% more"), 1.f, 0.f, true, 1.9f);
	WhistleHit(TEXT("A hurt foe takes only the hit"), 1.f, 0.f, false, 1.f);
	WhistleHit(TEXT("Area hits without a proc coefficient do not count"), 0.f, 0.f, true, 1.f);
	WhistleHit(TEXT("A barrier that takes the whole hit keeps the strike ready"), 1.f, 1.e4f, true, 0.f);
	WhistleHit(TEXT("The next hit on health still triggers it"), 1.f, 0.f, false, 1.9f);

	// Glacial Heart's frost field slows, not the hit. Hits without a proc coefficient leave no field.
	auto Slowed = MakeShared<TArray<TWeakObjectPtr<ADuckEnemyCharacter>>>();
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Slowed]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		APawn* Pawn = Controller ? Controller->GetPawn().Get() : nullptr;
		if (!TestTrue(TEXT("Slow setup"), PlayerState && Pawn)) return;
		// Earlier steps may have left a frost field here.
		TArray<ADuckHazardZone*> Fields;
		for (TActorIterator<ADuckHazardZone> It(Game); It; ++It) Fields.Add(*It);
		for (auto* Field : Fields) Field->Destroy();
		PlayerState->GetRelicComponent()->ClearRelics();
		PlayerState->GetRelicComponent()->AddRelic(FindRelic(UDuckContentRegistry::Get(Game), TEXT("GlacialHeart")), 1);
		for (int32 I = 0; I < 2; ++I)
		{
			// Far apart, so the frost field of one cannot chill the other.
			auto* Foe = SpawnDummyEnemy(Game, UDuckContentRegistry::Get(Game), Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * (500.f + 1200.f * I));
			Slowed->Add(Foe);
			PlayerState->GetDuckASC()->ApplyDamageToTarget(Foe, 1.f, 0.f, DuckTags::Damage_Physical, float(I));
		}
	}, 0.1f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Slowed]()
	{
		if (Slowed->Num() == 2 && (*Slowed)[1].IsValid())
		{
			TestFalse(TEXT("The hit itself does not slow"), (*Slowed)[1]->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		}
	}, 0.05f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Slowed]()
	{
		if (Slowed->Num() != 2 || !TestTrue(TEXT("Slow targets alive"), (*Slowed)[0].IsValid() && (*Slowed)[1].IsValid())) return;
		TestFalse(TEXT("Area hits do not slow"), (*Slowed)[0]->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		TestTrue(TEXT("The frost field slows"), (*Slowed)[1]->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		ClearEnemies(WeakState->GetWorld());
	}, 1.f));

	// =========================================================================
	// 4A. Volt Coil orb and Briar Mirror echo slashes, over real time
	// =========================================================================
	struct FRelicCheck
	{
		TArray<TWeakObjectPtr<ADuckEnemyCharacter>> Foes;
		TArray<float> Health;
		void Record()
		{
			Health.Reset();
			for (const auto& Foe : Foes) Health.Add(Foe.IsValid() ? Foe->GetDuckAttributeSet()->GetHealth() : 0.f);
		}
		bool Hurt(int32 I) const { return Foes[I].IsValid() && Foes[I]->GetDuckAttributeSet()->GetHealth() < Health[I]; }
	};
	auto Relic4 = MakeShared<FRelicCheck>();
	auto SavedCrit = MakeShared<float>(0.f);
	auto SwingDamage = MakeShared<float>(0.f);
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr)
		{
			ClearProjectiles(Game);
			ClearEnemies(Game);
			Controller->ServerSelectClassByIndex(0);
		}
	}, 0.1f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Relic4]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		auto* Pawn = Controller ? Cast<ADuckPlayerCharacter>(Controller->GetPawn()) : nullptr;
		const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
		if (!TestTrue(TEXT("Coil setup"), Pawn && PlayerState && Reg)) return;
		auto* RelicComp = PlayerState->GetRelicComponent();
		RelicComp->ClearRelics();
		if (auto* Data = FindRelic(Reg, TEXT("VoltCoil"))) RelicComp->AddRelic(Data, 1);
		const FVector Aim = Pawn->GetActorForwardVector().GetSafeNormal2D();
		for (float Distance : {400.f, 700.f, 1000.f}) Relic4->Foes.Add(SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Aim * Distance));
		Relic4->Record();
		auto Strike = [&]() { PlayerState->GetDuckASC()->ApplyDamageToTarget(Relic4->Foes[0].Get(), 1.f, 0.f, DuckTags::Damage_Physical); };
		Strike();
		TArray<ADuckProjectile*> Orbs = CollectFriendlyProjectiles(Game);
		if (!TestEqual(TEXT("Volt Coil releases one orb"), Orbs.Num(), 1)) return;
		TestTrue(TEXT("Orb heads for another foe"), Orbs[0]->FinalTarget.IsValid() && Orbs[0]->FinalTarget != Relic4->Foes[0]);
		Strike();
		TestEqual(TEXT("Volt Coil cooldown holds the next orb"), CollectFriendlyProjectiles(Game).Num(), 1);
		// The pick is random, so send this one past the middle foe.
		Orbs[0]->HomingTarget = Orbs[0]->FinalTarget = Relic4->Foes[2].Get();
		Relic4->Health[0] -= 3.f;
	}, 0.35f));
	QueueCapture(TEXT("volt-coil.png"), 0.12f);
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Relic4, SavedCrit, SwingDamage]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game || Relic4->Foes.Num() != 3) return;
		for (int32 I = 0; I < 3; ++I) TestTrue(FString::Printf(TEXT("Volt Coil shocks foe %d on the line"), I + 1), Relic4->Hurt(I));
		TestEqual(TEXT("Orb ends at its target"), CollectFriendlyProjectiles(Game).Num(), 0);

		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		auto* PlayerState = Controller->GetPlayerState<ADuckPlayerState>();
		auto* Pawn = Cast<ADuckPlayerCharacter>(Controller->GetPawn());
		const auto* Reg = UDuckContentRegistry::Get(Game);
		ClearEnemies(Game);
		Relic4->Foes.Reset();
		PlayerState->GetRelicComponent()->ClearRelics();
		if (auto* Data = FindRelic(Reg, TEXT("BriarMirror"))) PlayerState->GetRelicComponent()->AddRelic(Data, 1);
		if (auto* Data = FindRelic(Reg, TEXT("MaestroLyre"))) PlayerState->GetRelicComponent()->AddRelic(Data, 1);
		const FVector Aim = Pawn->GetActorForwardVector().GetSafeNormal2D();
		Controller->SetControlRotation(Aim.Rotation());
		Relic4->Foes.Add(SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Aim * 170.f));
		auto* DuckASC = PlayerState->GetDuckASC();
		DuckASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Primary));
		Relic4->Record();
		// No crits, so the slash can be compared with the swing.
		*SavedCrit = DuckASC->GetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute());
		DuckASC->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), -1.f);
		DuckASC->AbilityInputTagPressed(DuckTags::Ability_Primary);
		DuckASC->AbilityInputTagReleased(DuckTags::Ability_Primary);
		TestTrue(TEXT("Sword swing lands"), Relic4->Hurt(0));
		*SwingDamage = Relic4->Health[0] - Relic4->Foes[0]->GetDuckAttributeSet()->GetHealth();
		Relic4->Record();
		// Watch the slashes from the side in slow motion.
		if (auto* Camera = Game->SpawnActor<ACameraActor>())
		{
			const FVector Focus = Pawn->GetActorLocation() + Aim * 110.f;
			const FVector Eye = Focus + Pawn->GetActorRightVector() * 420.f - Aim * 120.f + FVector(0.f, 0.f, 90.f);
			Camera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
			Controller->SetViewTarget(Camera);
		}
		UGameplayStatics::SetGlobalTimeDilation(Game, 0.1f);
	}, 0.9f));
	QueueCapture(TEXT("briar-slash.png"), 1.8f);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([WeakState]()
	{
		if (UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr)
		{
			UGameplayStatics::SetGlobalTimeDilation(Game, 1.f);
			auto* Controller = Game->GetFirstPlayerController();
			Controller->SetViewTarget(Controller->GetPawn());
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Relic4, SavedCrit, SwingDamage]()
	{
		if (!TestTrue(TEXT("Briar foe alive"), Relic4->Foes.Num() == 1 && Relic4->Foes[0].IsValid())) return;
		const float Echo = Relic4->Health[0] - Relic4->Foes[0]->GetDuckAttributeSet()->GetHealth();
		TestTrue(FString::Printf(TEXT("Briar Mirror and one lyre add one 63%% slash (%.0f after a %.0f swing)"), Echo, *SwingDamage),
			FMath::IsNearlyEqual(Echo, *SwingDamage * 0.6325f, 1.f));
		auto* PlayerState = WeakState.IsValid() ? WeakState->GetWorld()->GetFirstPlayerController()->GetPlayerState<ADuckPlayerState>() : nullptr;
		if (PlayerState) PlayerState->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), *SavedCrit);
	}, 0.4f));

	// Sunfire Lantern: one shot per second must hold at 4%, then fade after the last shot.
	auto LanternFoe = MakeShared<TWeakObjectPtr<ADuckEnemyCharacter>>();
	auto LanternNext = MakeShared<double>(-1.);
	auto LanternShots = MakeShared<int32>(0);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakState, LanternFoe, LanternNext, LanternShots]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
		if (!TestTrue(TEXT("Lantern setup"), PlayerState && Reg && Controller->GetPawn())) return true;
		const double Now = Game->GetTimeSeconds();
		if (*LanternNext < 0.)
		{
			ClearEnemies(Game);
			PlayerState->GetRelicComponent()->ClearRelics();
			if (auto* Data = FindRelic(Reg, TEXT("SunfireLantern"))) PlayerState->GetRelicComponent()->AddRelic(Data, 1);
			*LanternFoe = SpawnDummyEnemy(Game, Reg, Controller->GetPawn()->GetActorLocation() + Controller->GetPawn()->GetActorForwardVector() * 500.f);
			*LanternNext = Now;
		}
		if (!TestTrue(TEXT("Lantern foe alive"), LanternFoe->IsValid())) return true;
		if (Now < *LanternNext) return false;
		auto* Foe = LanternFoe->Get();
		if (*LanternShots == 8)
		{
			TestEqual(TEXT("Marks are gone after the shots stop"), Foe->GetBonusDamageTaken(), 0.f);
			PlayerState->GetRelicComponent()->ClearRelics();
			return true;
		}
		PlayerState->GetDuckASC()->ApplyDamageToTarget(Foe, 1.f, 0.f, DuckTags::Damage_Physical);
		++*LanternShots;
		TestTrue(FString::Printf(TEXT("Shot %d leaves a %d%% mark"), *LanternShots, FMath::Min(*LanternShots, 4)),
			FMath::IsNearlyEqual(Foe->GetBonusDamageTaken(), FMath::Min(*LanternShots, 4) * 0.01f, 0.0001f));
		*LanternNext = Now + (*LanternShots == 8 ? 4.1 : 1.0);
		return false;
	}));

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
		double Closest = 1.e6;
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
			Controller->SetControlRotation((Check->Near->GetActorLocation() - Controller->PlayerCameraManager->GetCameraLocation()).Rotation());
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

			// Keep only the relic's own shots, so later damage can only come from them.
			int32 Found = 0;
			for (ADuckProjectile* Shot : CollectFriendlyProjectiles(Game))
			{
				if (Shot->VisualStyle != Case.Style)
				{
					Shot->Destroy();
					continue;
				}
				++Found;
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
			// The tug can carry a foe past the other one.
			if (Check->Near.IsValid() && Check->Side.IsValid()) Check->Closest = FMath::Min(Check->Closest, FVector::Dist2D(Check->Near->GetActorLocation(), Check->Side->GetActorLocation()));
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
				TestTrue(FString::Printf(TEXT("%s pulls foes together (%.0f -> %.0f, then %.0f)"), *Label, Check->Gap, Check->Closest, Gap), Check->Closest < Check->Gap - 40.);
				UE_LOG(LogTemp, Display, TEXT("%s gap %.0f, closest %.0f, at the end %.0f"), *Label, Check->Gap, Check->Closest, Gap);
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
			{TEXT("HourglassPearl"), 3},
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
