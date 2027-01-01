#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckEclipseVeil.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckFoxMark.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckHazardZone.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

namespace
{
	struct FVeilSet
	{
		TWeakObjectPtr<UDuckVeilBody> Veil;
		TWeakObjectPtr<ACameraActor> Camera;
		TWeakObjectPtr<AActor> Other;
		FVector Floor = FVector::ZeroVector;
	};

	UWorld* VeilWorld(FAutomationTestBase& Test, FString& Output)
	{
		UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		const auto* State = World ? World->GetGameState<ADuckGameState>() : nullptr;
		FString Run;
		FGuid Id;
		if (GIsEditor || !World || World->GetNetMode() != NM_Standalone || !State || State->StagePhase != EDuckStagePhase::MainMenu ||
			!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
		{
			Test.AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
			return nullptr;
		}
		Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
		IFileManager::Get().MakeDirectory(*Output, true);
		return World;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckVeilLooksTest, "Duck.Boss.LooksVeil",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Checks that every part of the Veil is there, and takes pictures: four sides beside a hero and a miniboss, then every pose. */
bool FDuckVeilLooksTest::RunTest(const FString& Parameters)
{
	FString Output;
	UWorld* World = VeilWorld(*this, Output);
	if (!World) return false;
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	TSharedRef<FVeilSet> Set = MakeShared<FVeilSet>();
	auto Step = [](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto Look = [=](const FVector& From, const FVector& At, float Fov)
	{
		if (!Set->Camera.IsValid()) return;
		Set->Camera->SetActorLocationAndRotation(Set->Floor + From, (At - From).Rotation());
		Set->Camera->GetCameraComponent()->SetFieldOfView(Fov);
	};
	auto Shoot = [=](const FString& Name) { FScreenshotRequest::RequestScreenshot(Output / Name + TEXT(".png"), false, false); };

	Mode->StartSinglePlayerRun(0);
	Step(1.f, [=]() { Mode->StartStage(3); });
	Step(1.5f, [=]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		Mode->ActivateBossPortal();
	});
	Step(4.f, [=, this]()
	{
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) It->Destroy();
		const FVector Center = Mode->GetWorldBuilder()->BossArenaCenter;
		FHitResult Hit;
		if (!TestTrue(TEXT("The arena has a floor"), World->LineTraceSingleByObjectType(Hit, Center, Center - FVector(0., 0., 900.), FCollisionObjectQueryParams(ECC_WorldStatic)))) return;
		Set->Floor = Hit.ImpactPoint;
		auto* Actor = World->SpawnActor<AActor>();
		auto* Veil = NewObject<UDuckVeilBody>(Actor);
		Veil->SetMobility(EComponentMobility::Movable);
		Actor->SetRootComponent(Veil);
		Veil->RegisterComponent();
		Actor->SetActorLocation(Set->Floor);
		Set->Veil = Veil;
		int32 Triangles = 0;
		for (const USceneComponent* Child : Veil->GetAttachChildren()) if (const auto* Part = Cast<UStaticMeshComponent>(Child))
		{
			if (!TestNotNull(TEXT("A part has its mesh"), Part->GetStaticMesh().Get())) continue;
			Triangles += Part->GetStaticMesh()->GetNumTriangles(0);
			TestFalse(Part->GetStaticMesh()->GetName() + TEXT(" has no collision"), Part->IsCollisionEnabled());
		}
		UE_LOG(LogTemp, Display, TEXT("VEIL body: %d triangles"), Triangles);
		TestTrue(TEXT("Triangles of a boss"), Triangles > 3000 && Triangles < 20000);

		UDuckEnemyData* const* Found = UDuckContentRegistry::Get(World)->GetAllEnemies().FindByPredicate([](const UDuckEnemyData* Enemy) { return Enemy && Enemy->BehaviorType == EDuckEnemyBehavior::MoonbladeMantis; });
		if (UDuckEnemyData* Data = Found ? *Found : nullptr)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Other = World->SpawnActorDeferred<ADuckEnemyCharacter>(ADuckMiniboss::ClassFor(Data), FTransform(Set->Floor + FVector(0., 430., 110.)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Other->AutoPossessAI = EAutoPossessAI::Disabled;
			Other->InitializeEnemy(Data, 1.f);
			Other->FinishSpawning(FTransform(Set->Floor + FVector(0., 430., 110.)));
			Set->Other = Other;
		}
		Set->Camera = World->SpawnActor<ACameraActor>();
		Set->Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		APawn* Hero = PC->GetPawn();
		Hero->SetActorLocationAndRotation(Set->Floor + FVector(0., -360., 96.), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
		PC->GetHUD()->bShowHUD = false;
		PC->SetViewTarget(Set->Camera.Get());
	});
	const TPair<const TCHAR*, FVector> Sides[] = {{TEXT("1-front"), FVector(1250., 0., 280.)}, {TEXT("2-left"), FVector(500., -1200., 280.)}, {TEXT("3-back"), FVector(-1250., 0., 330.)}, {TEXT("4-right"), FVector(500., 1200., 280.)}};
	for (const auto& Side : Sides)
	{
		Step(.6f, [=]() { Look(Side.Value, FVector(0., 0., 225.), 50.f); });
		Step(.5f, [=]() { Shoot(Side.Key); });
	}
	Step(.5f, [=]()
	{
		if (Set->Other.IsValid()) Set->Other->Destroy();
		PC->GetPawn()->SetActorLocation(Set->Floor + FVector(-900., -1500., 96.), false, nullptr, ETeleportType::TeleportPhysics);
		Look(FVector(380., 240., 420.), FVector(10., 0., 365.), 42.f);
	});
	Step(.5f, [=]() { Shoot(TEXT("5-face")); });

	// Each attack at the full wind-up, at the blow and after it
	struct FShot { const TCHAR* Name; EVeilPose Pose; float Duration; float At[3]; };
	static const FShot Shots[] = {
		{TEXT("SunHigh"), EVeilPose::SunHigh, 1.6f, {.5f, 1.35f, 1.62f}}, {TEXT("MoonLow"), EVeilPose::MoonLow, 1.6f, {.5f, 1.35f, 1.62f}}, {TEXT("SunSweep"), EVeilPose::SunSweep, .8f, {.65f, .8f, .93f}},
		{TEXT("MoonSweep"), EVeilPose::MoonSweep, .8f, {.65f, .8f, .93f}}, {TEXT("SunCall"), EVeilPose::SunCall, .8f, {.7f, .84f, -1.f}}, {TEXT("MoonCall"), EVeilPose::MoonCall, .8f, {.7f, .84f, -1.f}},
		{TEXT("Whirl"), EVeilPose::Whirl, .65f, {.5f, .72f, .95f}}, {TEXT("Call"), EVeilPose::Call, .9f, {.55f, 1.1f, -1.f}}, {TEXT("Worn"), EVeilPose::Worn, 0.f, {.9f, -1.f, -1.f}},
		{TEXT("Death"), EVeilPose::Death, 2.4f, {.4f, 1.2f, 2.2f}}
	};
	Step(.1f, [=]() { Look(FVector(1000., -640., 360.), FVector(30., 0., 240.), 56.f); });
	for (const FShot& Shot : Shots)
	{
		float Last = 0.f;
		Step(.35f, [=]() { if (Set->Veil.IsValid()) Set->Veil->Strike(0); });
		Step(.3f, [=]() { if (Set->Veil.IsValid()) Set->Veil->Strike(uint8(Shot.Pose), Shot.Duration); });
		for (int32 I = 0; I < 3 && Shot.At[I] > 0.f; ++I)
		{
			// A picture stalls the game, so wait for the time of the pose.
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
			{
				if (!Set->Veil.IsValid() || Set->Veil->GetPoseTime() < Shot.At[I] - .012f) return false;
				Shoot(FString::Printf(TEXT("pose-%s-%d"), Shot.Name, I));
				return true;
			}));
		}
	}
	// Walks and runs past the camera
	for (const float Speed : {320.f, 950.f})
	{
		Step(.4f, [=]() { if (Set->Veil.IsValid()) Set->Veil->Strike(0); });
		TSharedRef<float> Age = MakeShared<float>(0.f);
		TSharedRef<int32> Taken = MakeShared<int32>(0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
		{
			if (!Set->Veil.IsValid()) return true;
			*Age += World->GetDeltaSeconds();
			AActor* Actor = Set->Veil->GetOwner();
			Actor->SetActorLocationAndRotation(Set->Floor + FVector(-1300. + *Age * Speed, 0., 0.), FRotator::ZeroRotator);
			Look(FVector(-1300. + *Age * Speed + 320., -950., 260.), FVector(-1300. + *Age * Speed, 0., 215.), 54.f);
			if (*Age > .7f + .13f * *Taken && *Taken < 4) Shoot(FString::Printf(TEXT("%s-%d"), Speed > 500.f ? TEXT("run") : TEXT("walk"), (*Taken)++));
			return *Age > 1.9f;
		}));
	}
	Step(.5f, []() {});
	return true;
}


namespace
{
	using V = EVeilAttack;
	enum class EVeilAnswer : uint8 { Stand, Walk, Jump, Run };

	ADuckEclipseVeil* FindVeil(UWorld* World)
	{
		TActorIterator<ADuckEclipseVeil> It(World);
		return It && !It->IsDead() ? *It : nullptr;
	}
	template <typename T> int32 VeilCount(UWorld* World)
	{
		int32 Found = 0;
		for (TActorIterator<T> It(World); It; ++It) Found += IsValid(*It);
		return Found;
	}

	/** Sees a mark after a quarter of a second, walks to the nearest place that none covers, and dashes only when walking is too slow. */
	struct FVeilDodger
	{
		TMap<TWeakObjectPtr<AActor>, float> Seen;
		float SinceDash = 9.f;
		int32 Dashes = 0;

		void Think(ADuckPlayerCharacter& Hero, float DeltaTime, EVeilAnswer Answer)
		{
			const FVector Me = Hero.GetCharacterMovement()->GetActorFeetLocation();
			const double Walk = Hero.GetCharacterMovement()->MaxWalkSpeed * .85;
			SinceDash += DeltaTime;
			TArray<ADuckVeilMark*> Skies;
			TArray<ADuckFoxMark*> Fans;
			double Left = 100.;
			for (TActorIterator<ADuckVeilMark> It(Hero.GetWorld()); It; ++It) if ((Seen.FindOrAdd(*It) += DeltaTime) > .25f && It->GetAge() < It->Duration) Skies.Add(*It);
			for (TActorIterator<ADuckFoxMark> It(Hero.GetWorld()); It; ++It) if ((Seen.FindOrAdd(*It) += DeltaTime) > .25f) Fans.Add(*It);
			auto Burns = [&](const FVector& Spot, double* Soonest = nullptr)
			{
				bool bBurns = false;
				for (const ADuckVeilMark* Mark : Skies)
				{
					bool bHere = Mark->Covers(Spot);
					for (int32 I = 0; I < 8 && !bHere; ++I) bHere = Mark->Covers(Spot + FRotator(0., 45. * I, 0.).Vector() * 55.);
					if (bHere && Soonest) *Soonest = FMath::Min(*Soonest, double(Mark->Duration - Mark->GetAge()));
					bBurns |= bHere;
				}
				for (const ADuckFoxMark* Mark : Fans)
				{
					const bool bHere = FVector::Dist2D(Spot, Mark->GetActorLocation()) < Mark->Length + 55.;
					if (bHere && Soonest) *Soonest = FMath::Min(*Soonest, double(Mark->Duration - Mark->GetAge()));
					bBurns |= bHere;
				}
				return bBurns;
			};
			if (!Burns(Me, &Left)) return;
			if (Answer == EVeilAnswer::Jump)
			{
				if (Left < .24) Hero.Jump();
				return;
			}
			for (double Away = 60.; Away < 1600.; Away += 60.) for (int32 I = 0; I < 24; ++I)
			{
				const FVector Way = FRotator(0., 15. * I, 0.).Vector();
				if (Burns(Me + Way * Away)) continue;
				Hero.AddMovementInput(Way, 1.f);
				if (Away < Left * Walk || SinceDash < .4f || Hero.GetDashCharges() <= 0) return;
				SinceDash = 0.f;
				++Dashes;
				const auto* PS = Hero.GetPlayerState<ADuckPlayerState>();
				Hero.GetDuckASC()->TryActivateAbilityByClass(TSubclassOf<UGameplayAbility>(PS->GetSelectedClass()->UtilityAbility.Get()), true);
				return;
			}
		}
	};

	/** bBurning: the hero begins on the side that the attack burns. Otherwise on the side it spares. */
	struct FVeilCase { const TCHAR* Name; V Attack; bool bSun; bool bBurning; double Distance; EVeilAnswer Answer; bool bHurts; };

	class FVeilCaseCommand : public IAutomationLatentCommand
	{
	public:
		FVeilCaseCommand(FAutomationTestBase* InTest, UWorld* InWorld, const FVeilCase& InCase, const FString& InOutput) : Test(InTest), World(InWorld), Case(InCase), Output(InOutput) {}
		virtual ~FVeilCaseCommand() override { if (Watched.IsValid()) Watched->OnDamageTaken.Remove(Listener); }

		/** A place at this distance with a border between light and dark near it, but not under the feet */
		bool FindStart(const ADuckEclipseVeil& Veil, const FVector& Middle, FVector& Out) const
		{
			const bool bLit = Case.bSun != Case.bBurning;
			for (int32 I = 0; I < 72; ++I)
			{
				const FVector Spot = Middle + FRotator(0., 180. + 5. * I, 0.).Vector() * Case.Distance;
				bool bClear = Veil.IsLit(Spot) == bLit, bNear = false;
				for (int32 K = 0; K < 16; ++K)
				{
					const FVector Way = FRotator(0., 22.5 * K, 0.).Vector();
					bClear &= Veil.IsLit(Spot + Way * 220.) == bLit;
					bNear |= Veil.IsLit(Spot + Way * 700.) != bLit;
				}
				if (!bClear || !bNear) continue;
				Out = Spot;
				return true;
			}
			return false;
		}

		virtual bool Update() override
		{
			auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn());
			ADuckEclipseVeil* Veil = FindVeil(World);
			if (!Hero || !Veil) { Test->AddError(TEXT("The hero or the Veil is missing")); return true; }
			static const TCHAR* Answers[] = {TEXT("stands"), TEXT("walks"), TEXT("jumps"), TEXT("runs on")};
			const FString Name = FString::Printf(TEXT("%s %s, %s side, %s"), Case.bSun ? TEXT("Sun") : TEXT("Moon"), Case.Name, Case.bBurning ? TEXT("burning") : TEXT("spared"), Answers[uint8(Case.Answer)]);
			auto* Stats = Hero->GetDuckAttributeSet();
			const float DeltaTime = World->GetDeltaSeconds();
			if (Age == 0.f)
			{
				const FVector Floor = World->GetAuthGameMode<ADuckGameMode>()->GetWorldBuilder()->BossArenaCenter - FVector(0., 0., 140.);
				FVector Start;
				if (!Test->TestTrue(Name + TEXT(": there is a place to begin"), FindStart(*Veil, Floor, Start))) return true;
				Veil->SetActorLocation(Floor + FVector(0., 0., UDuckVeilBody::HalfHeight + 2.), false, nullptr, ETeleportType::TeleportPhysics);
				Hero->SetActorLocation(Start + FVector(0., 0., 96.), false, nullptr, ETeleportType::TeleportPhysics);
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				Hero->RefillDashCharges();
				World->GetFirstPlayerController()->SetControlRotation(FRotator(-12.f, (Floor - Start).Rotation().Yaw, 0.f));
				Watched = Stats;
				Listener = Stats->OnDamageTaken.AddLambda([this](AActor*, float Damage, bool, FVector) { Hits.Add(Damage); });
				if (!Test->TestTrue(Name + TEXT(" starts"), Veil->ForceSky(Case.Attack, Case.bSun))) return true;
			}
			Age += FMath::Max(DeltaTime, KINDA_SMALL_NUMBER);
			Hero->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
			if (Case.Answer == EVeilAnswer::Run)
			{
				// Straight on along the border, blind to every mark
				if (Course.IsZero())
				{
					double Best = -1.;
					for (int32 I = 0; I < 36; ++I)
					{
						const FVector Way = FRotator(0., 10. * I, 0.).Vector();
						double Same = 0.;
						for (double Away = 100.; Away < 2400. && Veil->IsLit(Hero->GetActorLocation() + Way * Away) != Case.bSun; Away += 100.) Same = Away;
						const double Score = Same - 600. * FMath::Abs(FVector::DotProduct(Way, (Veil->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D()));
						if (Score > Best) { Best = Score; Course = Way; }
					}
				}
				Hero->AddMovementInput(Course, 1.f);
			}
			else if (Case.Answer != EVeilAnswer::Stand) Dodger.Think(*Hero, DeltaTime, Case.Answer);
			const FString& Prompt = World->GetGameState<ADuckGameState>()->BossGimmickPrompt;
			bHint |= Prompt.Contains(TEXT("·")) && (Case.Attack == V::Whirl || Prompt.Contains(Case.bSun ? TEXT("SUN") : TEXT("MOON")));
			static const float Times[] = {.55f, 1.05f, 1.5f, 2.f, 2.75f};
			if (Case.Answer == EVeilAnswer::Stand && Case.bBurning && FParse::Param(FCommandLine::Get(), TEXT("DuckShots")) && Shot < UE_ARRAY_COUNT(Times) && Age > Times[Shot])
				FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("fight-%s%s-%d.png"), Case.bSun ? TEXT("Sun") : TEXT("Moon"), Case.Name, Shot++), true, false);
			if (Veil->GetVeilAttack() == Case.Attack && Age < 15.f) return false;
			FString List;
			for (float Hit : Hits) List += FString::Printf(TEXT(" %.0f"), Hit);
			UE_LOG(LogTemp, Display, TEXT("VEILCASE %s: %.2f s, hits:%s, dashes %d"), *Name, Age, List.IsEmpty() ? TEXT(" none") : *List, Dodger.Dashes);
			Test->TestTrue(Name + TEXT(" comes to an end"), Age < 15.f);
			Test->TestTrue(Name + TEXT(" says what it is"), bHint);
			if (Case.bHurts) Test->TestTrue(Name + TEXT(": it hits"), Hits.Num() > 0);
			else Test->TestEqual(Name + TEXT(": nothing hits"), Hits.Num(), 0);
			return true;
		}

	private:
		FAutomationTestBase* Test;
		UWorld* World;
		FVeilCase Case;
		FString Output;
		FVeilDodger Dodger;
		TArray<float> Hits;
		TWeakObjectPtr<UDuckAttributeSet> Watched;
		FDelegateHandle Listener;
		FVector Course = FVector::ZeroVector;
		float Age = 0.f;
		int32 Shot = 0;
		bool bHint = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckVeilTest, "Duck.Boss.Veil",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

/** The first two attacks teach the rule, every attack keeps to it, phases come in order, and nothing is left behind. */
bool FDuckVeilTest::RunTest(const FString& Parameters)
{
	FString Output;
	UWorld* World = VeilWorld(*this, Output);
	if (!World) return false;
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();
	auto Step = [](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto GetHero = [World]() { return Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn()); };
	auto Hit = [=](AActor* Target, float Damage) { GetHero()->GetDuckASC()->ApplyDamageToTarget(Target, Damage, 0.f, DuckTags::Damage_Physical, 0.f, GetHero()); };

	TestTrue(TEXT("Stage 3 is hers"), ADuckBossCharacter::GetStageBossClass(3) == ADuckEclipseVeil::StaticClass());
	Mode->StartSinglePlayerRun(0);
	Step(.5f, [=]() { Mode->StartStage(3); });
	Step(1.f, [=]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		Mode->ActivateBossPortal();
	});
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]() { return State->StagePhase == EDuckStagePhase::BossFight && FindVeil(World); },
		[this]() { AddError(TEXT("The Veil never came")); return true; }, 15.f));

	// Left alone, she begins with a slow sun and a slow moon.
	for (const bool bSun : {true, false})
	{
		TSharedRef<bool> Seen = MakeShared<bool>(false);
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this]()
		{
			ADuckEclipseVeil* Veil = FindVeil(World);
			if (!Veil || !GetHero()) return true;
			GetHero()->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), GetHero()->GetDuckAttributeSet()->GetMaxHealth());
			const int32 Attack = Veil->GetAttack();
			if (!*Seen && Attack)
			{
				*Seen = true;
				TestTrue(bSun ? TEXT("The first attack is noon") : TEXT("The second is midnight"), Attack == int32(V::Great) && Veil->IsSunAttack() == bSun);
				bool bSlow = false;
				for (TActorIterator<ADuckVeilMark> It(World); It; ++It) bSlow |= It->bSun == bSun && It->Duration > 2.5f;
				TestTrue(TEXT("It gives time to learn"), bSlow);
			}
			return *Seen && !Attack;
		}, [this]() { AddError(TEXT("The lesson never came")); return true; }, 12.f));
	}

	using A = EVeilAnswer;
	static const FVeilCase Cases[] = {
		{TEXT("Great"), V::Great, true, true, 700., A::Stand, true}, {TEXT("Great"), V::Great, true, false, 700., A::Stand, false}, {TEXT("Great"), V::Great, true, true, 700., A::Walk, false},
		{TEXT("Great"), V::Great, false, true, 700., A::Stand, true}, {TEXT("Great"), V::Great, false, false, 700., A::Stand, false}, {TEXT("Great"), V::Great, false, true, 700., A::Walk, false},
		{TEXT("Sweep"), V::Sweep, true, true, 800., A::Stand, true}, {TEXT("Sweep"), V::Sweep, true, false, 800., A::Stand, false}, {TEXT("Sweep"), V::Sweep, true, true, 800., A::Walk, false}, {TEXT("Sweep"), V::Sweep, true, true, 300., A::Walk, false},
		{TEXT("Sweep"), V::Sweep, false, true, 800., A::Stand, true}, {TEXT("Sweep"), V::Sweep, false, false, 800., A::Stand, false}, {TEXT("Sweep"), V::Sweep, false, true, 800., A::Walk, false}, {TEXT("Sweep"), V::Sweep, false, true, 300., A::Jump, false},
		{TEXT("Call"), V::Call, true, true, 900., A::Stand, true}, {TEXT("Call"), V::Call, true, false, 900., A::Stand, false}, {TEXT("Call"), V::Call, true, true, 900., A::Walk, false},
		{TEXT("Call"), V::Call, false, true, 900., A::Stand, true}, {TEXT("Call"), V::Call, false, false, 900., A::Stand, false}, {TEXT("Call"), V::Call, false, true, 900., A::Walk, false},
		{TEXT("Sweep"), V::Sweep, true, true, 800., A::Run, true}, {TEXT("Call"), V::Call, true, true, 900., A::Run, true}, {TEXT("Call"), V::Call, false, true, 900., A::Run, true},
		{TEXT("Whirl"), V::Whirl, true, true, 260., A::Stand, true}, {TEXT("Whirl"), V::Whirl, true, true, 260., A::Walk, false}
	};
	for (const FVeilCase& Case : Cases) ADD_LATENT_AUTOMATION_COMMAND(FVeilCaseCommand(this, World, Case, Output));

	// No blow skips a phase.
	for (int32 Phase = 2; Phase <= 3; ++Phase)
	{
		Step(.3f, [=, this]()
		{
			ADuckEclipseVeil* Veil = FindVeil(World);
			if (!Veil) return;
			for (int32 I = 0; I < 3; ++I) Hit(Veil, 1.e7f);
			TestFalse(TEXT("A huge blow does not end it"), Veil->IsDead());
			TestEqual(TEXT("It stops where the next phase starts"), Veil->GetHealthPercent(), Phase == 2 ? .66f : .33f, .002f);
		});
		Step(.15f, [=, this]()
		{
			ADuckEclipseVeil* Veil = FindVeil(World);
			if (!Veil) return;
			TestEqual(TEXT("Phases come in order"), Veil->BossPhase, Phase);
			TestEqual(TEXT("Nothing of the last phase is left"), VeilCount<ADuckFoxMark>(World) + VeilCount<ADuckVeilMark>(World), 0);
		});
		Step(1.38f, [=, this]()
		{
			auto* Veil = FindVeil(World);
			auto* Land = Mode->GetWorldBuilder();
			if (!TestNotNull(TEXT("Veil resumes combat"), Veil)) return;
			TestFalse(TEXT("Phase lock clears within 1.53 seconds"), Veil->GetAbilitySystemComponent()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
			TestTrue(FString::Printf(TEXT("Veil resumes in phase %d (move %d, movement %d)"), Phase, Veil->GetAttack(), int32(Veil->GetCharacterMovement()->MovementMode.GetValue())), Veil->GetVeilAttack() == (Phase == 2 ? V::Orbit : V::Eclipse));
			const FVector Center = Land->BossArenaCenter;
			if (Phase == 2)
			{
				for (double X : {-700., 700.}) for (double Y : {-700., 700.})
					TestEqual(TEXT("Alternating quadrants"), Veil->IsLit(Center + FVector(X, Y, 0.)), X * Y > 0.);
				TestTrue(TEXT("Several marks travel with the orb"), VeilCount<ADuckVeilMark>(World) >= 2);
			}
			else
			{
				const auto Pools = Land->GetLightPools();
				TestEqual(TEXT("Three refuges"), Pools.Num(), 3);
				TestFalse(TEXT("The centre is dark"), Veil->IsLit(Center));
				for (const FVector& Pool : Pools)
				{
					const FVector Out = (Pool - Center).GetSafeNormal2D();
					TestTrue(TEXT("Inner edge in light"), Veil->IsLit(Pool + Out * (ADuckWorldBuilder::LightPoolRadius - 10.)));
					TestFalse(TEXT("Outer edge in shadow"), Veil->IsLit(Pool + Out * (ADuckWorldBuilder::LightPoolRadius + 10.)));
				}
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots")))
				FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("fight-Dial-%d.png"), Phase), true, false);
		});
		Step(.52f, []() {});
		if (Phase == 3) Step(2.f, [=, this]()
		{
			auto* Veil = FindVeil(World);
			if (!TestNotNull(TEXT("The eclipse continues"), Veil)) return;
			TestFalse(TEXT("Moon follows the solar pulse"), Veil->IsSunAttack());
			TestEqual(TEXT("One warning inside each pool"), VeilCount<ADuckVeilMark>(World), 3);
		});
	}
	Step(.2f, [=, this]() { if (ADuckEclipseVeil* Veil = FindVeil(World)) TestTrue(TEXT("Something to clean up"), Veil->ForceSky(V::Call, true)); });
	Step(.4f, [=, this]()
	{
		ADuckEclipseVeil* Veil = FindVeil(World);
		if (!Veil) return;
		TestTrue(TEXT("There are marks"), VeilCount<ADuckVeilMark>(World) > 0);
		Hit(Veil, 1.e7f);
		TestTrue(TEXT("Now she dies"), Veil->IsDead());
	});
	Step(.3f, [=, this]() { TestEqual(TEXT("Nothing is left behind"), VeilCount<ADuckFoxMark>(World) + VeilCount<ADuckVeilMark>(World) + VeilCount<ADuckHazardZone>(World), 0); });
	Step(3.6f, [=, this]() { TestEqual(TEXT("Her body is gone"), VeilCount<ADuckEclipseVeil>(World), 0); });
	return true;
}

#endif
