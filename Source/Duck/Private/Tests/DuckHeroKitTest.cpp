#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckHeroEffects.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/FileManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GAS/DuckAbilities.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "HAL/IConsoleManager.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"

#include "DuckTestLane.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckHeroKitTest, "Duck.HeroKits",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
/** Chests and what falls out of them, played the same way as the kits. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckLootTest, "Duck.Loot",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace DuckHeroKitTest
{
	enum ESlot { Primary, Secondary, Utility, Special };

	struct FRun
	{
		FAutomationTestBase& T;
		ADuckPlayerCharacter* Hero = nullptr;
		APlayerController* PC = nullptr;
		UDuckAbilitySystemComponent* ASC = nullptr;
		UDuckAttributeSet* Stats = nullptr;
		const UDuckCharacterClassData* Class = nullptr;
		FVector Home, Forward, Right;
		float Age = 0.f, Delta = 0.f;
		FVector Last = FVector::ZeroVector;	// Free for a case to use
		TArray<ADuckEnemyCharacter*> Foes;
		TArray<float> Dealt;	// Attack Power lost by each foe since the case began
		FString Blows;	// Each loss and when it came, for the log
		// Free for a case to use
		int32 Stage = 0;
		float A = 0.f, B = 0.f, C = 0.f;
		FVector Mark = FVector::ZeroVector;
		ADuckLootChest* Chest = nullptr;
		TArray<ADuckLootPickup*> Loot;

		UDuckPlayerMovement* Move() const { return Hero->GetDuckMovement(); }
		float Speed() const { return Move()->Velocity.Size(); }
		void Look(const FVector& Way) const { PC->SetControlRotation(Way.Rotation()); }
		// The crosshair belongs to the camera, which hangs beside the duck.
		void LookAt(const FVector& Point) const { Look(Point - PC->PlayerCameraManager->GetCameraLocation()); }
		bool Use(ESlot Slot) const
		{
			UClass* const Kit[] = {Class->PrimaryAbility.Get(), Class->SecondaryAbility.Get(), Class->UtilityAbility.Get(), Class->SpecialAbility.Get()};
			return ASC->TryActivateAbilityByClass(Kit[Slot], true);
		}
		void Hold(EDuckHeld Button, bool bHeld = true) const { Move()->SetHeld(Button, bHeld); }
		void Jump() const
		{
			Hold(EDuckHeld::Jump);
			Hero->DoDuckJump();
		}
		void Fly(const FVector& Offset, const FVector& Velocity) const
		{
			Hero->SetActorLocation(Home + Offset, false, nullptr, ETeleportType::TeleportPhysics);
			Move()->SetMovementMode(MOVE_Falling);
			Move()->Velocity = Velocity;
		}
		FVector GroundAt(float Ahead, float Side) const
		{
			const FVector Spot = Home + Forward * Ahead + Right * Side;
			FHitResult Ground;
			return Hero->GetWorld()->LineTraceSingleByObjectType(Ground, Spot + FVector(0, 0, 500), Spot - FVector(0, 0, 900), FCollisionObjectQueryParams(ECC_WorldStatic)) ? Ground.ImpactPoint : Spot;
		}
		void AddChest(bool bLarge, EDuckChestKind Kind, float SacrificeChance)
		{
			const FTransform Place((-Forward).Rotation(), GroundAt(240.f, 0.f));
			Chest = Hero->GetWorld()->SpawnActorDeferred<ADuckLootChest>(ADuckLootChest::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Chest->bGuaranteedRareOrBetter = bLarge;
			Chest->Kind = Kind;
			Chest->SacrificeChance = SacrificeChance;
			Chest->FinishSpawning(Place);
			Hero->GetPlayerState<ADuckPlayerState>()->GetInventoryComponent()->AddGold(Chest->GoldCost);
		}
		void FindLoot()
		{
			for (TActorIterator<ADuckLootPickup> It(Hero->GetWorld()); It; ++It) if (It->PickupKind != EDuckPickupKind::Gold) Loot.AddUnique(*It);
		}
		ADuckEnemyCharacter* AddFoe(float Ahead, float Side = 0.f)
		{
			UDuckEnemyData* Data = nullptr;
			for (auto* Candidate : UDuckContentRegistry::Get(Hero->GetWorld())->GetAllEnemies()) if (Candidate->EnemyId == TEXT("ObsidianCharger")) Data = Candidate;
			FVector Spot = Home + Forward * Ahead + Right * Side;
			FHitResult Ground;
			if (Hero->GetWorld()->LineTraceSingleByObjectType(Ground, Spot + FVector(0, 0, 500), Spot - FVector(0, 0, 900), FCollisionObjectQueryParams(ECC_WorldStatic))) Spot.Z = Ground.ImpactPoint.Z + 110.;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Foe = Data ? Hero->GetWorld()->SpawnActor<ADuckEnemyCharacter>(Spot, (-Forward).Rotation(), Params) : nullptr;
			if (!T.TestNotNull(TEXT("Dummy"), Foe)) return nullptr;
			Foe->InitializeEnemy(Data, 1.f);
			if (auto* AI = Foe->GetController()) AI->SetActorTickEnabled(false);
			Foe->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 1.e6f);
			Foe->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1.e6f);
			Foes.Add(Foe);
			Dealt.Add(0.f);
			return Foe;
		}
		void Near(const TCHAR* What, float Value, float Wanted, float Margin)
		{
			T.TestTrue(FString::Printf(TEXT("%s: %.2f, wanted %.2f"), What, Value, Wanted), FMath::Abs(Value - Wanted) <= Margin);
		}
	};

	struct FCase
	{
		int32 Class;
		const TCHAR* Name;
		float Seconds;
		TFunction<void(FRun&)> Begin;
		TFunction<void(FRun&)> Each;
		TFunction<void(FRun&)> Check;
		TArray<float> Pictures;
		float Fps = 60.f;
	};

	class FPlay : public IAutomationLatentCommand
	{
	public:
		FPlay(FAutomationTestBase* InTest, UWorld* InWorld, FString InOutput, TArray<FCase> InCases)
			: Test(InTest), World(InWorld), Output(MoveTemp(InOutput)), Cases(MoveTemp(InCases))
		{
			// Every frame counts the same: a slow screenshot must not swallow a wind-up.
			FApp::SetUseFixedTimeStep(true);
			FApp::SetFixedDeltaTime(1. / 60.);
		}
		virtual ~FPlay() override { FApp::SetUseFixedTimeStep(false); }

		virtual bool Update() override
		{
			UWorld* Game = World.Get();
			auto* Mode = Game ? Game->GetAuthGameMode<ADuckGameMode>() : nullptr;
			if (!Test->TestNotNull(TEXT("Game mode"), Mode)) return true;
			const double Now = Game->GetTimeSeconds();
			if (Now < NextTime) return false;
			if (Index == Cases.Num()) return true;
			const FCase& Case = Cases[Index];

			if (Case.Class != CurrentClass)
			{
				// The first run would play on the map behind the title, which has no free lane. The next one builds its own.
				if (CurrentClass == INDEX_NONE) Mode->StartSinglePlayerRun(Case.Class);
				CurrentClass = Case.Class;
				Mode->StartSinglePlayerRun(CurrentClass);
				Mode->ThreatDirector->SetDirectorPaused(true);
				Mode->ThreatDirector->ClearAllNonBossEnemies();
				bNewClass = true;
				NextTime = Now + 2.;
				return false;
			}
			auto* PC = Game->GetFirstPlayerController();
			auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
			if (!Test->TestNotNull(TEXT("Hero"), Hero)) return true;
			auto* Stats = Hero->GetPlayerState<ADuckPlayerState>();

			if (!Run)
			{
				if (bNewClass)
				{
					bNewClass = false;
					Home = Hero->GetActorLocation();
					Forward = Hero->GetActorForwardVector().GetSafeNormal2D();
					DuckTestLane::Find(*Mode->GetWorldBuilder(), Home, Forward);
					Test->AddInfo(FString::Printf(TEXT("Lane from %s towards %s"), *Home.ToCompactString(), *Forward.ToCompactString()));
					Stats->GetRelicComponent()->ClearRelics();
				}
				for (TActorIterator<ADuckEnemyCharacter> It(Game); It; ++It) It->Destroy();
				for (TActorIterator<ADuckProjectile> It(Game); It; ++It) It->Destroy();
				for (TActorIterator<ADuckHazardZone> It(Game); It; ++It) It->Destroy();
				for (TActorIterator<ADuckLootPickup> It(Game); It; ++It) It->Destroy();
				FApp::SetFixedDeltaTime(1. / Case.Fps);
				Run = MakeUnique<FRun>(FRun{*Test});
				Run->Hero = Hero;
				Run->PC = PC;
				Run->ASC = Stats->GetDuckASC();
				Run->Stats = Stats->GetDuckAttributeSet();
				Run->Class = Stats->GetSelectedClass();
				Run->Home = Home;
				Run->Forward = Forward;
				Run->Right = FVector::CrossProduct(FVector::UpVector, Forward);
				FGameplayTagContainer Cooldowns;
				for (const FGameplayTag Tag : {FGameplayTag(DuckTags::Cooldown_Primary), FGameplayTag(DuckTags::Cooldown_Secondary), FGameplayTag(DuckTags::Cooldown_Utility), FGameplayTag(DuckTags::Cooldown_Special)}) Cooldowns.AddTag(Tag);
				Run->ASC->RemoveActiveEffectsWithGrantedTags(Cooldowns);
				Run->ASC->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), 0.f);
				// Some weapons add critical chance, which would make the damage random.
				if (const float Luck = Run->Stats->GetCritChance(); Luck > 0.f)
				{
					FDuckStatBonus NoLuck;
					NoLuck.CritChance = -Luck;
					Run->ASC->ApplyStatBonusesEffect(NoLuck);
				}
				Run->ASC->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 5000.f);
				Run->ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 5000.f);
				Hero->RefillDashCharges();
				Run->Move()->CancelPunchCharge();
				Run->Move()->StopMove();
				for (const EDuckHeld Button : {EDuckHeld::Jump, EDuckHeld::Dash, EDuckHeld::Hook}) Run->Hold(Button, false);
				Run->Move()->StopMovementImmediately();
				Hero->SetActorLocationAndRotation(Home, Forward.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
				Run->Look(Forward);
				if (Case.Begin) Case.Begin(*Run);
				Began = 0.;
				Picture = 0;
				NextTime = Now + .7;
				return false;
			}

			if (Began == 0.) Began = Now;
			Run->Age = Now - Began;
			// The weather of the stage hurts foes as well and would spoil the numbers.
			for (TActorIterator<ADuckHazardZone> It(Game); It; ++It) if (It->GetOwner() != Hero && It->GetInstigator() != Hero) It->Destroy();
			Run->Delta = Game->GetDeltaSeconds();
			const float Power = FMath::Max(1.f, Run->Stats->GetAttackPower());
			for (int32 I = 0; I < Run->Foes.Num(); ++I)
			{
				if (!IsValid(Run->Foes[I])) continue;
				const float Lost = (1.e6f - Run->Foes[I]->GetDuckAttributeSet()->GetHealth()) / Power;
				if (Lost > Run->Dealt[I] + .01f) Run->Blows += FString::Printf(TEXT(" %.2f at %.2f s"), Lost - Run->Dealt[I], Run->Age);
				Run->Dealt[I] = Lost;
			}
			if (Case.Each) Case.Each(*Run);
			if (Case.Pictures.IsValidIndex(Picture) && Run->Age >= Case.Pictures[Picture])
			{
				FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("%02d-%s-%d.png"), Index + 1, Case.Name, ++Picture), true, false);
			}
			if (Run->Age < Case.Seconds) return false;

			FString Damage;
			for (const float Loss : Run->Dealt) Damage += FString::Printf(TEXT(" %.2f"), Loss);
			Test->AddInfo(FString::Printf(TEXT("%s: damage in AP%s, moved %.0f, a %.2f b %.2f c %.2f, blows%s"), Case.Name, *Damage, FVector::Dist2D(Hero->GetActorLocation(), Home), Run->A, Run->B, Run->C, *Run->Blows));
			Case.Check(*Run);
			Run.Reset();
			++Index;
			NextTime = Now + .15;
			return false;
		}

	private:
		FAutomationTestBase* Test;
		TWeakObjectPtr<UWorld> World;
		FString Output;
		TArray<FCase> Cases;
		TUniquePtr<FRun> Run;
		FVector Home, Forward;
		double NextTime = 0., Began = 0.;
		int32 Index = 0, Picture = 0, CurrentClass = INDEX_NONE;
		bool bNewClass = false;
	};
}

namespace DuckHeroKitTest
{
	bool Play(FAutomationTestBase& Test, const TCHAR* Folder, TArray<FCase> Cases)
	{
		UWorld* World = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && Context.WorldType == EWorldType::Game && Context.World()->GetNetMode() == NM_Standalone) World = Context.World();
		}
		if (!World || !World->GetAuthGameMode<ADuckGameMode>())
		{
			Test.AddError(TEXT("Run this in a standalone -game session"));
			return false;
		}
		FString Tag;
		FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Tag);
		const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / (Tag.IsEmpty() ? Folder : *Tag));
		IFileManager::Get().MakeDirectory(*Output, true);

		// The same ground every time. A random start has a rock or a chest in the way now and then.
		constexpr int32 Layout = 32;
		if (auto* Seed = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.LayoutSeed"))) Seed->Set(Layout);
		for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It) It->GenerateCampaignLayout(1, Layout);
		// -DuckCase=punch plays only the cases with that in their name.
		if (FString Only; FParse::Value(FCommandLine::Get(), TEXT("DuckCase="), Only)) Cases.RemoveAll([&Only](const FCase& Case) { return !FString(Case.Name).Contains(Only); });
		FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShareable(new FPlay(&Test, World, Output, MoveTemp(Cases))));
		return true;
	}
}

bool FDuckHeroKitTest::RunTest(const FString& Parameters)
{
	using namespace DuckHeroKitTest;
	enum { Ironbeak, Ricochet, Solaris, Vex, Bramble };
	auto Once = [](FRun& R, TFunctionRef<void()> Act, int32 At = 0) { if (R.Stage == At) { ++R.Stage; Act(); } };
	auto PunchScore = [](float Speed) { return FMath::Pow(FMath::Clamp(Speed / 2600.f, 0.f, 1.f), 1.3f); };
	const FVector Up = FVector::UpVector;
	TArray<FCase> Cases;

	// --- Ironbeak
	Cases.Add({Ironbeak, TEXT("knuckle"), 1.2f, [](FRun& R) { R.AddFoe(190.f); }, [=](FRun& R) { Once(R, [&] { R.A = R.Stats->GetShield(); R.Use(Primary); }); }, [](FRun& R)
	{
		R.T.TestTrue(TEXT("The knuckle hits"), R.Dealt[0] > .5f);
		R.T.TestTrue(TEXT("The knuckle gives no barrier"), R.Stats->GetShield() <= R.A + .1f);
	}, {.15f}});
	Cases.Add({Ironbeak, TEXT("hook"), 2.6f, [](FRun& R) { R.AddFoe(3300.f); }, [=](FRun& R)
	{
		Once(R, [&]
		{
			R.LookAt(R.Foes[0]->GetActorLocation() + Up * 40.f);
			R.Hold(EDuckHeld::Hook);
			R.T.TestTrue(TEXT("The hook finds the foe"), R.Use(Secondary));
		});
		if (R.Move()->GetMove() == EDuckMove::Hook)
		{
			R.A = FMath::Max(R.A, R.Speed());
			R.B = R.Age;
		}
		R.C = FMath::Max(R.C, R.Hero->GetActorLocation().Z - R.Home.Z);
	}, [](FRun& R)
	{
		R.Near(TEXT("Hook speed"), R.A, 3000.f, 330.f);
		R.T.TestTrue(TEXT("The pull lasts long enough to cross the field"), R.B > .7f && R.B <= 2.1f);
		R.T.TestTrue(TEXT("It flies in an arc"), R.C > 200.f);
		R.T.TestTrue(TEXT("It arrives"), FVector::Dist2D(R.Hero->GetActorLocation(), R.Home) > 2300.);
	}, {.15f, .45f, .8f}});
	Cases.Add({Ironbeak, TEXT("hook-release"), 1.f, [](FRun& R) { R.AddFoe(3300.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation() + Up * 40.f); R.Hold(EDuckHeld::Hook); R.Use(Secondary); });
		// From the side the picture shows the cable.
		if (R.Age > .15f && R.Age < .4f) R.Look((R.Forward + R.Right * .8f).GetSafeNormal());
		if (R.Age > .4f) Once(R, [&] { R.Hold(EDuckHeld::Hook, false); }, 1);
		if (R.Age > .5f) Once(R, [&] { R.A = R.Speed(); R.T.TestTrue(TEXT("Letting go ends the pull"), R.Move()->GetMove() == EDuckMove::None); }, 2);
	}, [](FRun& R) { R.T.TestTrue(TEXT("The momentum stays"), R.A > 1600.f); }, {.3f, .5f}});
	Cases.Add({Ironbeak, TEXT("dash-air"), 1.f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Fly(Up * 420.f, R.Forward * 1200.f); R.Hero->AddMovementInput(R.Forward, 1.f); R.Use(Utility); });
		R.Hero->AddMovementInput(R.Forward, 1.f);
		R.A = FMath::Max(R.A, float(R.Move()->Velocity.Size2D()));
		if (R.Age > .55f) Once(R, [&] { R.B = R.Move()->Velocity.Size2D(); }, 1);
	}, [](FRun& R)
	{
		R.Near(TEXT("An air dash adds three quarters of a dash to the speed"), R.A, 2344.f, 120.f);
		R.T.TestTrue(TEXT("Part of it stays"), R.B > 1380.f && R.B < 1800.f);
	}, {.1f}});
	Cases.Add({Ironbeak, TEXT("dash-length"), 1.f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Hero->AddMovementInput(R.Forward, 1.f); R.Use(Utility); });
		if (R.Age > .5f) Once(R, [&] { R.A = FVector::Dist2D(R.Hero->GetActorLocation(), R.Home); }, 1);
	}, [](FRun& R) { R.Near(TEXT("The dash is as long as before"), R.A, 745.f, 70.f); }, {}});
	Cases.Add({Ironbeak, TEXT("dive"), 1.6f, [](FRun& R) { R.AddFoe(780.f); R.AddFoe(780.f, 700.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.Hold(EDuckHeld::Dash); R.Use(Utility); });
		if (R.Age > .12f) Once(R, [&] { R.Jump(); }, 1);
		if (R.Move()->GetMove() == EDuckMove::Dive)
		{
			R.A = 1.f;
			R.B = FMath::Min(R.B, float(R.Move()->Velocity.Z));
			R.C = FMath::Max(R.C, R.Hero->GetActorLocation().Z - R.Home.Z);
		}
	}, [](FRun& R)
	{
		R.T.TestTrue(TEXT("Jumping in a held dash dives"), R.A > 0.f);
		R.T.TestTrue(TEXT("It first goes up a bit"), R.C > 40.f && R.C < 400.f);
		R.T.TestTrue(TEXT("It falls fast"), R.B < -900.f);
		R.T.TestTrue(TEXT("Touched foes are hit"), R.Dealt[0] > 2.3f);
		R.T.TestTrue(TEXT("There is no shockwave"), R.Dealt[1] <= 0.f);
	}, {.2f, .34f, .5f}});
	Cases.Add({Ironbeak, TEXT("dive-air"), 1.6f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Fly(Up * 420.f, R.Forward * 600.f); R.Hold(EDuckHeld::Dash); R.Use(Utility); });
		if (R.Age > .3f) Once(R, [&] { R.Jump(); }, 1);
		if (R.Move()->GetMove() != EDuckMove::Dive) return;
		R.A = FMath::Max(R.A, float(R.Move()->Velocity.Size2D()));
		R.B = FMath::Min(R.B, float(R.Move()->Velocity.Z));
	}, [](FRun& R)
	{
		// 600 to begin with, and what stays of the air dash
		R.Near(TEXT("The dive keeps the speed of the dash"), R.A, 1080.f, 40.f);
		R.T.TestTrue(TEXT("It drops like a stone"), R.B < -2000.f);
	}, {.4f, .55f, .65f}});
	Cases.Add({Ironbeak, TEXT("dash-jump"), 1.f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Hold(EDuckHeld::Dash); R.Use(Utility); });
		if (R.Age > .08f) Once(R, [&] { R.Hold(EDuckHeld::Dash, false); }, 1);
		if (R.Age > .3f) Once(R, [&] { R.Jump(); }, 2);
		if (R.Move()->GetMove() == EDuckMove::Dive) R.A = 1.f;
		R.B = FMath::Max(R.B, float(R.Move()->Velocity.Z));
	}, [](FRun& R)
	{
		R.T.TestEqual(TEXT("Without Shift it is a normal jump"), R.A, 0.f);
		R.T.TestTrue(TEXT("The jump works"), R.B > 400.f);
	}, {}});
	// Standing on the ground works too, and the cooldown waits for the throw.
	Cases.Add({Ironbeak, TEXT("punch-ground"), 1.1f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Look(R.Forward); R.T.TestTrue(TEXT("The punch starts on the ground"), R.Use(Special)); });
		float Whole = 0.f;
		if (R.Age > .1f) Once(R, [&] { R.ASC->AbilityInputTagReleased(DuckTags::Ability_Special); }, 1);
		if (R.Age > .4f) Once(R, [&]
		{
			R.T.TestTrue(TEXT("Letting go of the key changes nothing"), R.Move()->IsChargingPunch() && R.Move()->IsMovingOnGround());
			R.ASC->GetCooldownRemainingForTag(DuckTags::Cooldown_Special, R.A, Whole);
			R.T.TestEqual(TEXT("No cooldown while it is drawn back"), R.A, 0.f);
		}, 2);
		if (R.Move()->IsChargingPunch()) R.Last.X = R.Age;
		if (R.Move()->GetMove() == EDuckMove::Punch) R.B = FMath::Max(R.B, R.Speed());
		if (R.Age > .7f) Once(R, [&] { R.ASC->GetCooldownRemainingForTag(DuckTags::Cooldown_Special, R.C, Whole); }, 3);
	}, [](FRun& R)
	{
		R.Near(TEXT("It is drawn back for half a second"), float(R.Last.X), .5f, .04f);
		R.T.TestTrue(TEXT("Then it flies by itself"), R.B > 550.f && R.B < 900.f);
		R.T.TestTrue(TEXT("Then the cooldown runs"), R.C > 1.f);
	}, {.4f}});
	Cases.Add({Ironbeak, TEXT("punch-landing"), .9f, nullptr, [=](FRun& R)
	{
		Once(R, [&]
		{
			R.Fly(Up * 45.f - R.Forward * 130.f, R.Forward * 1000.f - Up * 200.f);
			R.Look(R.Forward);
			R.T.TestTrue(TEXT("The punch starts just above the ground"), R.Use(Special));
		});
		if (R.Age > .4f) Once(R, [&]
		{
			R.A = R.Move()->IsMovingOnGround() && R.Move()->IsChargingPunch() ? 1.f : 0.f;
			R.Move()->CancelPunchCharge();
		}, 1);
		if (R.Move()->GetMove() == EDuckMove::Punch) R.B = 1.f;
	}, [](FRun& R)
	{
		R.T.TestTrue(TEXT("Touching the ground does not let the punch go"), R.A == 1.f);
		R.T.TestTrue(TEXT("A fall into the abyss can still put it down"), R.B == 0.f && !R.Move()->IsChargingPunch());
	}, {.15f, .38f}});
	// Run, jump and dash with the fist drawn back. The speed at the end counts, not the standstill at the start.
	Cases.Add({Ironbeak, TEXT("punch-moves"), 2.2f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Look(R.Forward); R.Use(Special); });
		if (R.Move()->GetMove() == EDuckMove::None) R.Hero->AddMovementInput(R.Forward, 1.f);
		if (R.Age > .2f) Once(R, [&] { R.Jump(); }, 1);
		if (R.Age > .36f) Once(R, [&]
		{
			R.T.TestTrue(TEXT("Jumping works meanwhile"), R.Move()->IsFalling() && R.Move()->Velocity.Z > 100.f && R.Move()->IsChargingPunch());
			R.T.TestTrue(TEXT("So does the dash"), R.Use(Utility));
		}, 2);
		if (R.Age > .44f) Once(R, [&]
		{
			R.T.TestTrue(TEXT("The dash is under way with the fist still drawn"), R.Move()->GetMove() == EDuckMove::Burst && R.Move()->IsChargingPunch());
			R.A = R.Speed();
		}, 3);
		if (R.Move()->GetMove() == EDuckMove::Punch) R.B = FMath::Max(R.B, R.Speed());
	}, [=](FRun& R)
	{
		R.T.TestTrue(TEXT("The dash is fast"), R.A > 1100.f);
		R.Near(TEXT("The punch has the speed of the dash it came out of"), R.B, FMath::Lerp(600.f, 3600.f, PunchScore(R.A)), 140.f);
	}, {.18f, .34f, .43f, .56f}});
	// The speed at the end of the half second decides how strong it is.
	for (const float Pace : {0.f, 1300.f, 2600.f})
	{
		const float Score = PunchScore(Pace);
		const bool bSlow = Pace == 0.f;
		const float Way = FMath::Lerp(600.f, 3600.f, Score) * FMath::Lerp(.2f, 1.2f, Score);
		Cases.Add({Ironbeak, bSlow ? TEXT("punch-still") : Pace < 2000.f ? TEXT("punch-half") : TEXT("punch-fast"), 3.f, [=](FRun& R) { R.AddFoe(bSlow ? 150.f : 900.f); }, [=](FRun& R)
		{
			Once(R, [&]
			{
				// The other way at first: only the end counts.
				if (!bSlow) R.Fly(Up * 260.f - R.Forward * 130.f, FVector::ZeroVector);
				R.Look(R.Forward);
				R.T.TestTrue(TEXT("The punch starts"), R.Use(Special));
			});
			if (R.Foes.Num() && R.Move()->IsChargingPunch())
			{
				R.LookAt(R.Foes[0]->GetActorLocation());
				R.C = R.Age;
				if (R.Age > .2f && !bSlow) R.Fly(Up * 260.f - R.Forward * 130.f, R.Forward * Pace);
			}
			if (R.Move()->GetMove() == EDuckMove::Punch)
			{
				R.A = FMath::Max(R.A, R.Speed());
				R.B += FVector::Dist(R.Hero->GetActorLocation(), R.Last);
			}
			R.Last = R.Hero->GetActorLocation();
		}, [=](FRun& R)
		{
			R.Near(TEXT("Always after half a second"), R.C, .5f, .04f);
			R.Near(TEXT("Punch speed"), R.A, FMath::Lerp(600.f, 3600.f, Score), bSlow ? 60.f : 150.f);
			// The freeze on impact makes the clock useless here, so measure the way.
			// At full power it goes farther than this lane. The case after these measures that.
			if (!bSlow && Pace < 2000.f) R.Near(TEXT("Punch distance"), R.B, Way, Way * .08f);
			R.Near(TEXT("Punch damage"), R.Dealt[0], FMath::Lerp(2.f, 7.2f, Score), .2f);
		}, {.18f, .45f, .56f}});
	}
	Cases.Add({Ironbeak, TEXT("punch-reach"), 2.2f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Look(R.Forward); R.Use(Special); });
		if (R.Age > .2f && R.Move()->IsChargingPunch()) { R.Fly(Up * 2600.f, R.Forward * 2600.f); R.Last = R.Hero->GetActorLocation(); }
		if (R.Move()->GetMove() == EDuckMove::Punch) { R.A = FMath::Max(R.A, R.Speed()); R.B = FVector::Dist(R.Hero->GetActorLocation(), R.Last); }
	}, [](FRun& R)
	{
		R.Near(TEXT("Top speed"), R.A, 3600.f, 40.f);
		R.Near(TEXT("Longest punch"), R.B, 4320.f, 150.f);
	}, {}});
	// The faster the duck, the bigger the fist and the higher the hum.
	Cases.Add({Ironbeak, TEXT("punch-power"), 1.4f, nullptr, [=](FRun& R)
	{
		const auto* Effects = R.Hero->FindComponentByClass<UDuckHeroEffects>();
		Once(R, [&] { R.Look(R.Forward); R.Use(Special); });
		if (R.Move()->IsChargingPunch()) R.Fly(Up * 260.f, R.Forward * (R.Age < .25f ? 250.f : 2600.f));
		if (R.Age > .2f) Once(R, [&] { R.A = Effects->GetHumPitch(); R.B = R.Hero->GetShownPunchScore(); }, 1);
		if (R.Age > .45f) Once(R, [&]
		{
			R.T.TestTrue(FString::Printf(TEXT("The hum rises from %.2f to %.2f"), R.A, Effects->GetHumPitch()), R.A > .5f && Effects->GetHumPitch() > R.A + .8f);
			R.Near(TEXT("Hardly any power when slow"), R.B, .05f, .03f);
			R.Near(TEXT("All of it at full speed"), R.Hero->GetShownPunchScore(), 1.f, .02f);
		}, 2);
		if (R.Age > 1.2f) Once(R, [&] { R.T.TestEqual(TEXT("It falls silent after the throw"), Effects->GetHumPitch(), 0.f); }, 3);
	}, [](FRun&) {}, {.18f, .42f, .56f}});
	Cases.Add({Ironbeak, TEXT("punch-cancel"), 1.7f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.Fly(Up * 260.f, R.Forward * -900.f); R.Look(R.Forward); R.Use(Special); });
		if (R.Age > .45f) Once(R, [&] { R.Fly(Up * 260.f, R.Forward * 1800.f); }, 1);
		if (R.Age > .6f) Once(R, [&] { R.T.TestTrue(TEXT("The punch is on its way"), R.Move()->GetMove() == EDuckMove::Punch); R.Jump(); }, 2);
		if (R.Age > .7f) Once(R, [&] { R.A = R.Move()->Velocity.Size2D(); R.T.TestTrue(TEXT("Jumping cancels the punch"), R.Move()->GetMove() == EDuckMove::None); }, 3);
	}, [](FRun& R) { R.T.TestTrue(TEXT("Some momentum stays"), R.A > 700.f && R.A < 2200.f); }, {}});

	// The same moves on a slow computer: as far, as fast and as strong. All times are whole frames at both rates.
	const auto Smooth = MakeShared<TMap<FString, FVector>>();
	struct FPace { const TCHAR* Name; float Foe; float At; TFunction<void(FRun&)> Go; TFunction<void(FRun&)> Later; };
	const TArray<FPace> Paces = {
		{TEXT("pace-punch"), 0.f, 2.1f, [=](FRun& R) { R.Fly(Up * 420.f - R.Forward * 100.f, R.Forward * -900.f); R.Look(R.Forward); R.Use(Special); }, nullptr},
		{TEXT("pace-punch-foe"), 1500.f, 2.3f, [=](FRun& R) { R.Fly(Up * 260.f - R.Forward * 100.f, R.Forward * -900.f); R.Look(R.Forward); R.Use(Special); },
			[=](FRun& R)
			{
				if (R.Move()->IsChargingPunch()) R.LookAt(R.Foes[0]->GetActorLocation());
				if (R.Age > .39f && !R.Stage)
				{
					R.Stage = 1;
					R.Fly(Up * 260.f - R.Forward * 100.f, R.Forward * 2300.f);
				}
			}},
		{TEXT("pace-punch-rush"), 0.f, .8f, [=](FRun& R) { R.Fly(Up * 420.f, R.Forward * 900.f); R.Look(R.Forward); R.Use(Special); }, nullptr},
		{TEXT("pace-hook"), 3300.f, .7f, [=](FRun& R) { R.LookAt(R.Foes[0]->GetActorLocation() + Up * 40.f); R.Hold(EDuckHeld::Hook); R.Use(Secondary); }, nullptr},
		{TEXT("pace-dash"), 0.f, .4f, [=](FRun& R) { R.Fly(Up * 420.f, R.Forward * 1200.f); R.Hero->AddMovementInput(R.Forward, 1.f); R.Use(Utility); }, [](FRun& R) { R.Hero->AddMovementInput(R.Forward, 1.f); }},
		{TEXT("pace-dive"), 0.f, .6f, [=](FRun& R) { R.Fly(Up * 420.f, R.Forward * 600.f); R.Hold(EDuckHeld::Dash); R.Use(Utility); }, [](FRun& R) { if (R.Age > .29f && !R.Stage) { R.Stage = 1; R.Jump(); } }}};
	for (const FPace& Pace : Paces)
	{
		for (const float Fps : {60.f, 20.f, 10.f})
		{
			Cases.Add({Ironbeak, Pace.Name, Pace.At + .2f, [Pace](FRun& R) { if (Pace.Foe > 0.f) R.AddFoe(Pace.Foe); }, [Pace](FRun& R)
			{
				if (R.Mark.IsZero())
				{
					Pace.Go(R);
					R.Mark = R.Hero->GetActorLocation();
				}
				if (Pace.Later) Pace.Later(R);
				if (R.Age > .005f) R.C = FMath::Max(R.C, R.Speed());
				if (R.B == 0.f && R.Age > Pace.At - .005f)
				{
					const FVector Way = R.Hero->GetActorLocation() - R.Mark;
					R.A = FVector::DotProduct(Way, R.Forward);
					R.B = Way.Z;
				}
			}, [Smooth, Pace, Fps](FRun& R)
			{
				const FVector Got(R.A, R.B, R.C);
				if (Fps == 60.f) { Smooth->Add(Pace.Name, Got); return; }
				const FVector Want = Smooth->FindRef(Pace.Name);
				R.Near(*FString::Printf(TEXT("%s: distance at %.0f fps"), Pace.Name, Fps), Got.X, Want.X, FMath::Max(40., Want.X * .03));
				R.Near(*FString::Printf(TEXT("%s: height at %.0f fps"), Pace.Name, Fps), Got.Y, Want.Y, 60.f);
				R.Near(*FString::Printf(TEXT("%s: top speed at %.0f fps"), Pace.Name, Fps), Got.Z, Want.Z, Want.Z * .03f);
				if (R.Dealt.Num()) R.T.TestTrue(FString::Printf(TEXT("%s: the foe is hit at %.0f fps"), Pace.Name, Fps), R.Dealt[0] > 0.f);
			}, {}, Fps});
		}
	}

	// --- Ricochet
	Cases.Add({Ricochet, TEXT("revolver"), .9f, [](FRun& R) { R.AddFoe(800.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); });
		if (R.Age > .1f) Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); R.Use(Primary); }, 1);
	}, [](FRun& R) { R.Near(TEXT("One strong shot"), R.Dealt[0], 1.6f, .05f); }, {.16f}});
	Cases.Add({Ricochet, TEXT("roll-fan"), 2.4f, [](FRun& R) { R.AddFoe(1050.f, -330.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.Hero->AddMovementInput(R.Forward, 1.f); R.Use(Utility); });
		if (R.Age > .6f) Once(R, [&] { R.T.TestEqual(TEXT("Six rounds loaded"), R.Hero->GetRollShots(), 6); R.LookAt(R.Foes[0]->GetActorLocation()); }, 1);
		// The hero still slides a little, so keep aiming. The first round flies where the camera looks.
		if (R.Age > .6f) R.LookAt(R.Foes[0]->GetActorLocation());
		if (R.Age > .75f) Once(R, [&] { R.Use(Primary); }, 2);
	}, [](FRun& R)
	{
		R.Near(TEXT("Six quick rounds, 40% of a shot each"), R.Dealt[0], 3.84f, .08f);
		R.T.TestEqual(TEXT("Then it is empty"), R.Hero->GetRollShots(), 0);
	}, {.15f, .85f, 1.f}});
	Cases.Add({Ricochet, TEXT("roll-held"), 1.9f, [](FRun& R)
	{
		R.AddFoe(800.f);
		FDuckStatBonus Fast;
		Fast.AttackSpeed = 1.5f;
		R.ASC->ApplyStatBonusesEffect(Fast, 1.f, 6.f);
	}, [=](FRun& R)
	{
		Once(R, [&] { R.Hero->LoadRollShots(6); });
		R.LookAt(R.Foes[0]->GetActorLocation());
		// The trigger stays down all the time.
		if (R.Age > .1f) R.Use(Primary);
		if (R.Dealt[0] < 3.9f) R.A = R.Dealt[0];
		if (R.B == 0.f && R.Dealt[0] > 3.7f) R.B = R.Age;
	}, [](FRun& R)
	{
		R.Near(TEXT("Nothing but the six rounds at first"), R.A, 3.84f, .08f);
		R.T.TestTrue(FString::Printf(TEXT("Attack speed quickens the six (all in by %.2f s)"), R.B), R.B > 0.f && R.B < .42f);
		R.T.TestTrue(TEXT("Heavy rounds follow"), R.Dealt[0] > R.A + 1.5f);
	}, {}});
	Cases.Add({Ricochet, TEXT("glaive"), 2.6f, [](FRun& R) { R.AddFoe(700.f); R.AddFoe(850.f, 260.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); });
		if (R.Age > .1f) Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); R.Use(Secondary); }, 1);
	}, [](FRun& R) { R.T.TestTrue(TEXT("The glaive bounces"), R.Dealt[0] > 0.f && R.Dealt[1] > 0.f); }, {.3f, .6f}});
	// Share of its health the foe has left, and what the shot is worth then
	struct FDeadeye { const TCHAR* Name; float Left, Scale; bool bRoll; };
	for (const FDeadeye Shot : {FDeadeye{TEXT("deadeye-healthy"), 1.f, 2.f, false}, {TEXT("deadeye-hurt"), .75f, 3.f, false}, {TEXT("deadeye-half"), .5f, 4.f, false}, {TEXT("deadeye-low"), .3f, 8.f, false}, {TEXT("deadeye-dying"), .04f, 12.f, false}, {TEXT("deadeye-rolled"), 1.f, 2.f, true}})
	{
		Cases.Add({Ricochet, Shot.Name, 1.4f, [=](FRun& R)
		{
			R.AddFoe(900.f);
			R.AddFoe(1250.f);
			// The health stays at a million, so the damage can be read off it.
			for (auto* Foe : R.Foes) if (Foe) Foe->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 1.e6f / Shot.Left);
		}, [=](FRun& R)
		{
			Once(R, [&]
			{
				// Luck must not matter.
				R.ASC->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), 5.f);
				if (Shot.bRoll) R.Hero->LoadRollShots(6);
				R.LookAt(R.Foes[0]->GetActorLocation());
			});
			if (R.Age > .1f) Once(R, [&]
			{
				R.LookAt(R.Foes[0]->GetActorLocation());
				R.Use(Special);
				R.T.TestEqual(TEXT("The loaded rounds are gone"), R.Hero->GetRollShots(), 0);
				float Whole = 0.f;
				R.ASC->GetCooldownRemainingForTag(DuckTags::Cooldown_Special, R.C, Whole);
			}, 1);
		}, [=](FRun& R)
		{
			if (Shot.bRoll) R.T.TestTrue(TEXT("Deadeye crits after a roll"), R.Dealt[0] > Shot.Scale * 1.4f);
			else R.Near(TEXT("Deadeye damage without a crit"), R.Dealt[0], Shot.Scale, Shot.Scale * .03f);
			R.T.TestTrue(TEXT("It does not go through"), R.Dealt[1] <= 0.f);
			R.Near(TEXT("Cooldown"), R.C, 5.f, .1f);
		}, {.2f, .5f}});
	}
	// One second after the roll the quick rounds are gone, and with them the sure crit.
	Cases.Add({Ricochet, TEXT("roll-expires"), 2.f, nullptr, [=](FRun& R)
	{
		Once(R, [&] { R.T.TestTrue(TEXT("Rolls"), R.Use(Utility)); });
		if (R.Hero->GetRollShots() > 0) R.A = R.Age;
		if (R.Age > 1.1f) Once(R, [&] { R.B = R.Hero->GetRollShotsLeft(); }, 1);
	}, [](FRun& R)
	{
		R.Near(TEXT("The rounds last a second after the roll"), R.A, 1.28f, .05f);
		R.Near(TEXT("The bar shows what is left"), R.B, .18f, .05f);
		R.T.TestEqual(TEXT("Then they are gone"), R.Hero->GetRollShots(), 0);
	}, {.9f, 1.5f}});

	// --- Solaris
	Cases.Add({Solaris, TEXT("stars"), 1.1f, [](FRun& R) { R.AddFoe(650.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); });
		if (R.Age > .1f) Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); R.Use(Primary); }, 1);
		if (R.Foes[0]->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled)) R.A = 1.f;
	}, [](FRun& R)
	{
		R.T.TestTrue(TEXT("The stars hit together"), R.Dealt[0] > 1.f);
		R.T.TestEqual(TEXT("No slow"), R.A, 0.f);
	}, {.18f, .3f}});
	Cases.Add({Solaris, TEXT("ascent-hover"), 2.2f, [](FRun& R) { R.AddFoe(170.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.C = R.Hero->GetDashRechargeDuration(); R.Use(Utility); R.Hold(EDuckHeld::Jump); });
		R.A = FMath::Max(R.A, float(R.Hero->GetActorLocation().Z - R.Home.Z));
		if (R.Age > 1.9f) Once(R, [&] { R.B = R.Move()->Velocity.Z; R.T.TestTrue(TEXT("Hovers"), R.Move()->IsHovering()); }, 1);
	}, [](FRun& R)
	{
		R.Near(TEXT("The bolt below"), R.Dealt[0], 1.4f, .05f);
		R.T.TestTrue(TEXT("It bounces up"), R.A > 750.f);
		R.Near(TEXT("Hover fall speed"), R.B, -190.f, 12.f);
		R.Near(TEXT("Seconds for a charge"), R.C, 6.f, .05f);
	}, {.12f, .4f, 1.7f}});
	Cases.Add({Solaris, TEXT("starfall"), 4.5f, [](FRun& R) { R.AddFoe(900.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); });
		if (R.Age > .1f) Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); R.Use(Special); }, 1);
	}, [](FRun& R) { R.T.TestTrue(TEXT("Starfall hits"), R.Dealt[0] > 2.f); }, {1.f, 2.2f}});

	// --- Vex
	Cases.Add({Vex, TEXT("shine"), 1.6f, nullptr, [=](FRun& R)
	{
		const auto* Effects = R.Hero->FindComponentByClass<UDuckHeroEffects>();
		Once(R, [&] { R.Look(-R.Forward); R.ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 0.9f, 1.f); });
		if (R.Age > .5f) Once(R, [&] { R.T.TestTrue(TEXT("An invulnerable duck shines"), Effects->IsShining()); }, 1);
		if (R.Age > 1.5f) Once(R, [&] { R.T.TestFalse(TEXT("Then it stops"), Effects->IsShining()); }, 2);
	}, [](FRun&) {}, {.5f, .75f, 1.55f}});
	// The heroes have no crit chance here, so a blow above its share of Attack Power would be one that the reave adds.
	const TSharedRef<TArray<float>> Before = MakeShared<TArray<float>>();
	Cases.Add({Vex, TEXT("reave"), 4.f, [=](FRun& R)
	{
		R.AddFoe(200.f);
		R.AddFoe(240.f, 130.f);
		R.AddFoe(240.f, -130.f);
		R.AddFoe(800.f);
		Before->Init(0.f, R.Foes.Num());
		R.ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1000.f);
	}, [=](FRun& R)
	{
		R.LookAt(R.Foes[3]->GetActorLocation());
		R.Use(Primary);
		for (int32 I = 0; I < R.Dealt.Num(); ++I)
		{
			const float Blow = R.Dealt[I] - (*Before)[I];
			if (Blow < .01f) continue;
			(*Before)[I] = R.Dealt[I];
			++R.Stage;
			bool bPlain = false;
			for (const float Share : {.38f, .45f, .9f, 1.1f}) bPlain |= FMath::IsNearlyEqual(Blow, Share, .03f);
			R.T.TestTrue(FString::Printf(TEXT("A plain blow of the reave: %.2f"), Blow), bPlain);
		}
		// Health comes back once a second for every hero.
		const float Health = R.Stats->GetHealth(), Healed = R.A > 0.f ? Health - R.A : 0.f;
		if (Healed > .1f) R.Near(TEXT("Only the usual regeneration heals"), Healed, R.Hero->GetPlayerState<ADuckPlayerState>()->GetHealthRegenPerSecond(), .5f);
		R.A = Health;
	}, [](FRun& R)
	{
		R.T.TestTrue(FString::Printf(TEXT("The reave lands many blows: %d"), R.Stage), R.Stage >= 25);
		R.T.TestTrue(TEXT("The wave reaches the far foe"), R.Dealt[3] > 1.f);
	}, {.3f, .75f}});
	Cases.Add({Vex, TEXT("scythe"), 4.f, [](FRun& R) { R.AddFoe(800.f, 200.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.Use(Secondary); });
	}, [](FRun& R) { R.Near(TEXT("Five cuts of the hunting scythe"), R.Dealt[0], 3.f, .1f); }, {.3f, .8f, 1.5f}});
	Cases.Add({Vex, TEXT("step"), .6f, nullptr, [=](FRun& R)
	{
		Once(R, [&]
		{
			R.Look((R.Forward + Up * .3f).GetSafeNormal());
			const FVector From = R.Hero->GetActorLocation();
			R.Use(Utility);
			R.A = FVector::Dist(From, R.Hero->GetActorLocation());
		});
	}, [](FRun& R) { R.Near(TEXT("Five meters"), R.A, 500.f, 12.f); }, {.05f}});
	Cases.Add({Vex, TEXT("omnislash"), 3.6f, [](FRun& R) { R.AddFoe(700.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); });
		if (R.Age > .1f) Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); R.Use(Special); }, 1);
	}, [](FRun& R) { R.T.TestTrue(TEXT("The flurry hits many times"), R.Dealt[0] > 4.f); }, {.5f}});

	// --- Bramble
	Cases.Add({Bramble, TEXT("spores"), 1.6f, [](FRun& R) { R.AddFoe(600.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); });
		if (R.Age > .1f) Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); R.Use(Primary); }, 1);
	}, [](FRun& R) { R.Near(TEXT("Three spores"), R.Dealt[0], 1.2f, .05f); }, {.25f}});
	Cases.Add({Bramble, TEXT("flask"), 2.4f, [](FRun& R) { R.AddFoe(260.f); }, [=](FRun& R)
	{
		Once(R, [&]
		{
			R.ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1000.f);
			R.ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 0.f);
			R.A = R.Stats->GetHealth();
			R.Look((R.Forward * .3f - Up).GetSafeNormal());
		});
		if (R.Age > .1f) Once(R, [&] { R.LookAt(R.Foes[0]->GetActorLocation()); R.Use(Secondary); }, 1);
		if (R.B == 0.f && R.Stats->GetHealth() > R.A + 100.f) R.B = (R.Stats->GetHealth() - R.A) / R.Stats->GetMaxHealth();
		R.C = FMath::Max(R.C, R.Stats->GetShield());
		if (R.Foes[0]->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled)) R.Mark.X = 1.;
	}, [](FRun& R)
	{
		R.T.TestTrue(TEXT("The flask heals at once, then slowly"), R.B >= .045f && R.B < .13f);
		R.T.TestTrue(TEXT("More follows"), (R.Stats->GetHealth() - R.A) / R.Stats->GetMaxHealth() > R.B + .05f);
		R.T.TestTrue(TEXT("It gives barrier"), R.C > 0.f);
		R.T.TestTrue(TEXT("It slows foes without hurting them"), R.Dealt[0] <= 0.f && R.Mark.X > 0.);
	}, {.2f, .4f, 1.4f}});
	Cases.Add({Bramble, TEXT("leap"), 1.6f, [](FRun& R) { R.AddFoe(750.f); }, [=](FRun& R)
	{
		Once(R, [&] { R.Hero->AddMovementInput(R.Forward, 1.f); R.Use(Utility); });
		R.A = FMath::Max(R.A, float(R.Move()->Velocity.Size2D()));
	}, [](FRun& R) { R.T.TestTrue(TEXT("The leap carries forward, slower than a dash"), R.A > 900.f && R.A < 2100.f); }, {.4f, .9f}});
	Cases.Add({Bramble, TEXT("epidemic"), 3.f, [](FRun& R) { R.AddFoe(600.f); R.AddFoe(800.f, 300.f); R.AddFoe(900.f, -300.f); }, [=](FRun& R)
	{
		Once(R, [&]
		{
			R.ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1000.f);
			R.A = R.Stats->GetHealth();
			R.LookAt(R.Foes[0]->GetActorLocation());
		});
		if (R.Age > .1f) Once(R, [&]
		{
			R.LookAt(R.Foes[0]->GetActorLocation());
			// Regeneration goes on all the time, so only this moment counts.
			const float Before = R.Stats->GetHealth();
			R.Use(Special);
			R.B = (R.Stats->GetHealth() - Before) / R.Stats->GetMaxHealth() / R.ASC->GetHealingScale();
		}, 1);
	}, [](FRun& R)
	{
		R.T.TestTrue(TEXT("The whole pack is hit"), R.Dealt[0] > 1.f && R.Dealt[1] > 1.f && R.Dealt[2] > 1.f);
		R.Near(TEXT("Heals half of max HP"), R.B, .5f, .005f);
	}, {.4f, 1.f}});

	// --- Phantom Feather: only the midair jumps it grants go higher, and more copies do not raise them further
	for (const int32 Copies : {0, 1, 3})
	{
		for (const int32 Class : {int32(Ironbeak), int32(Vex)})
		{
			const int32 Own = Class == Vex ? 1 : 0;
			Cases.Add({Class, Class == Vex ? TEXT("feather-vex") : TEXT("feather-ironbeak"), 1.5f, nullptr, [=](FRun& R)
			{
				Once(R, [&]
				{
					auto* Relics = R.Hero->GetPlayerState<ADuckPlayerState>()->GetRelicComponent();
					Relics->ClearRelics();
					for (auto* Relic : UDuckContentRegistry::Get(R.Hero->GetWorld())->GetAllRelics()) if (Copies && Relic->RelicId == TEXT("PhantomFeather")) Relics->AddRelic(Relic, Copies);
					R.Jump();
				});
				// Seen in the frame after each press. The jump on the ground is number 0.
				const int32 Seen = FMath::FloorToInt(R.Last.X);
				if (R.Stage == Seen + 1 && R.Move()->Velocity.Z > 500.f)
				{
					const float Expected = Seen == 0 ? 680.f : Seen <= Own ? 660.f : 660.f * FMath::Sqrt(1.2f);
					R.Near(*FString::Printf(TEXT("Jump %d with %d feathers"), Seen, Copies), R.Move()->Velocity.Z, Expected, 30.f);
					R.Last.X += 1.;
				}
				if (R.Age > .2f * R.Stage + .15f && R.Stage < 5) { ++R.Stage; R.Fly(Up * 300.f, FVector::ZeroVector); R.Jump(); }
			}, [=](FRun& R)
			{
				R.T.TestEqual(TEXT("Jumps in one flight"), FMath::RoundToInt32(R.Last.X), 1 + Own + Copies);
				R.Hero->GetPlayerState<ADuckPlayerState>()->GetRelicComponent()->ClearRelics();
			}, {}});
		}
	}

	return Play(*this, TEXT("herokits"), MoveTemp(Cases));
}

bool FDuckLootTest::RunTest(const FString& Parameters)
{
	using namespace DuckHeroKitTest;
	auto Once = [](FRun& R, TFunctionRef<void()> Act, int32 At = 0) { if (R.Stage == At) { ++R.Stage; Act(); } };
	TArray<FCase> Cases;

	struct FKind { const TCHAR* Name; bool bLarge; EDuckChestKind Kind; float Sacrifice; int32 Count; };
	for (const FKind Kind : {FKind{TEXT("chest"), false, EDuckChestKind::Relic, 0.f, 1}, FKind{TEXT("large"), true, EDuckChestKind::Relic, 0.f, 1},
		FKind{TEXT("twin"), false, EDuckChestKind::Twin, 0.f, 2}, FKind{TEXT("sacrifice"), false, EDuckChestKind::Relic, 1.f, 1}})
	{
		// A is when the loot leaves the chest, B when it shows what it is.
		const float Burst = Kind.bLarge ? 1.1f : .7f;
		Cases.Add({0, Kind.Name, Burst + 2.7f, [=](FRun& R) { R.AddChest(Kind.bLarge, Kind.Kind, Kind.Sacrifice); }, [=](FRun& R)
		{
			// Beside the chest, so the hero does not hide it.
			R.LookAt(R.Chest->GetActorLocation() + FVector(0, 0, 60));
			Once(R, [&]
			{
				IDuckInteractableInterface::Execute_Interact(R.Chest, R.Hero);
				R.FindLoot();
				R.T.TestTrue(TEXT("It opens at once"), R.Chest->bIsOpened);
				R.T.TestEqual(TEXT("The loot waits inside"), R.Loot.Num(), Kind.Count);
			});
			const float Lid = R.Chest->LidHinge->GetRelativeRotation().Quaternion().AngularDistance(FQuat::Identity) * 180.f / PI;
			if (R.Age < Burst - .05f) R.C = FMath::Max(R.C, Lid);
			for (const ADuckLootPickup* Item : R.Loot)
			{
				if (Item->LootState == EDuckLootState::Falling && R.A == 0.f) R.A = R.Age;
				if (Item->IsShown() && R.B == 0.f) R.B = R.Age;
				if (Item->IsShown()) continue;
				if (Item->CanInteract_Implementation(R.Hero) || Item->CoreMesh->IsVisible()) R.Mark.X = 1.;
			}
		}, [=](FRun& R)
		{
			R.T.TestTrue(FString::Printf(TEXT("The lid only rattles at first (%.0f degrees)"), R.C), R.C > 3.f && R.C < 25.f);
			R.Near(TEXT("Loot flies out as the lid bursts open"), R.A, Burst + .05f, .06f);
			R.Near(TEXT("Seconds in the air"), R.B - R.A, 1.36f, .25f);
			R.T.TestEqual(TEXT("Nobody can see or take it before it lands"), R.Mark.X, 0.);
			for (const ADuckLootPickup* Item : R.Loot)
			{
				R.T.TestTrue(TEXT("Then it shows"), Item->IsShown() && Item->CoreMesh->IsVisible() && Item->CanInteract_Implementation(R.Hero));
				const double Away = FVector::Dist2D(Item->GetActorLocation(), R.Chest->GetActorLocation());
				R.T.TestTrue(FString::Printf(TEXT("It lies in front of the chest (%.0f)"), Away), Away > 140. && Away < 260.);
				R.T.TestTrue(TEXT("It does not lie on the hero"), FVector::Dist2D(Item->GetActorLocation(), R.Hero->GetActorLocation()) > 90.);
				R.T.TestEqual(TEXT("A Sacrifice only when it should"), Item->RelicData->IsSacrifice(), Kind.Sacrifice > 0.f);
			}
			R.T.TestTrue(TEXT("The lid rests open"), FMath::Abs(R.Chest->LidHinge->GetRelativeRotation().Quaternion().AngularDistance(FQuat::Identity) * 180.f / PI - 108.f) < 1.f);
			R.T.TestFalse(TEXT("The light is gone"), R.Chest->RarityBeamMesh->IsVisible());
			R.Chest->Destroy();
		}, {.1f, Burst * .55f, Burst + .03f, Burst + .1f, Burst + .3f, Burst + .7f, Burst + 1.25f, Burst + 1.5f, Burst + 1.75f, Burst + 2.4f}});
	}
	// One of each rarity side by side, to compare the lights and the landings.
	Cases.Add({0, TEXT("rarities"), 2.4f, [](FRun& R)
	{
		for (int32 I = 0; I < 4; ++I)
		{
			UDuckRelicData* Relic = nullptr;
			for (auto* Candidate : UDuckContentRegistry::Get(R.Hero->GetWorld())->GetAllRelics()) if (Candidate->Rarity == EDuckRarity(I) && !Candidate->IsSacrifice()) Relic = Candidate;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Item = R.Hero->GetWorld()->SpawnActor<ADuckLootPickup>(R.GroundAt(520.f, (I - 1.5f) * 190.f) + FVector(0, 0, 40), FRotator::ZeroRotator, Params);
			Item->InitAsRelic(Relic);
			Item->LaunchAfter(.75f, FVector(0, 0, 560));
			R.Loot.Add(Item);
		}
	}, [](FRun& R) { R.LookAt(R.GroundAt(520.f, 0.f) + FVector(0, 0, 130)); }, [](FRun& R)
	{
		for (const ADuckLootPickup* Item : R.Loot) R.T.TestTrue(TEXT("Shown after the fall"), Item->IsShown());
	}, {.25f, .6f, 1.f, 1.2f, 1.3f, 1.45f, 2.f}});
	// Equipment that is swapped out is no surprise.
	Cases.Add({0, TEXT("swap"), 1.f, nullptr, [=](FRun& R)
	{
		Once(R, [&]
		{
			auto* Registry = UDuckContentRegistry::Get(R.Hero->GetWorld());
			auto* Bag = R.Hero->GetPlayerState<ADuckPlayerState>()->GetInventoryComponent();
			UDuckItemData* Old = Registry->GetRandomActiveItem(nullptr);
			Bag->SetActiveItem(Old);
			auto* Item = R.Hero->GetWorld()->SpawnActor<ADuckLootPickup>(R.GroundAt(150.f, 0.f), FRotator::ZeroRotator);
			Item->InitAsActiveItem(Registry->GetRandomActiveItem(Old));
			Item->Interact_Implementation(R.Hero);
			for (TActorIterator<ADuckLootPickup> It(R.Hero->GetWorld()); It; ++It) if (It->ItemData == Old) R.Loot.Add(*It);
			R.T.TestTrue(TEXT("The old one shows at once"), R.Loot.Num() == 1 && R.Loot[0]->IsShown() && R.Loot[0]->CoreMesh->IsVisible());
		});
	}, [](FRun& R) {}, {.4f}});
	return Play(*this, TEXT("loot"), MoveTemp(Cases));
}

#endif
