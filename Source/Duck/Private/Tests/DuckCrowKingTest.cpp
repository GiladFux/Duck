#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowShadow.h"
#include "Boss/DuckCrowSpell.h"
#include "Boss/DuckCrowSun.h"
#include "Boss/DuckFoxMark.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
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
	struct FCrowSet
	{
		TWeakObjectPtr<UDuckCrowBody> Crow;
		TWeakObjectPtr<ACameraActor> Camera;
		TWeakObjectPtr<AActor> Other;
		FVector Floor = FVector::ZeroVector;
	};

	UWorld* CrowWorld(FAutomationTestBase& Test, FString& Output)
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckCrowLooksTest, "Duck.Boss.LooksCrow",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Checks that every part of Malcor is there, and takes pictures: four sides beside a hero and a miniboss, then every pose. */
bool FDuckCrowLooksTest::RunTest(const FString& Parameters)
{
	FString Output;
	UWorld* World = CrowWorld(*this, Output);
	if (!World) return false;
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	TSharedRef<FCrowSet> Set = MakeShared<FCrowSet>();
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
	Step(1.f, [=]() { Mode->StartStage(5); });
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
		auto* Crow = NewObject<UDuckCrowBody>(Actor);
		Crow->SetMobility(EComponentMobility::Movable);
		Actor->SetRootComponent(Crow);
		Crow->RegisterComponent();
		Actor->SetActorLocation(Set->Floor);
		Set->Crow = Crow;
		int32 Triangles = 0;
		for (const USceneComponent* Child : Crow->GetAttachChildren()) if (const auto* Part = Cast<UStaticMeshComponent>(Child))
		{
			if (!TestNotNull(TEXT("A part has its mesh"), Part->GetStaticMesh().Get())) continue;
			Triangles += Part->GetStaticMesh()->GetNumTriangles(0);
			TestFalse(Part->GetStaticMesh()->GetName() + TEXT(" has no collision"), Part->IsCollisionEnabled());
		}
		UE_LOG(LogTemp, Display, TEXT("CROW body: %d triangles"), Triangles);
		TestTrue(TEXT("Triangles of a boss"), Triangles > 3000 && Triangles < 20000);

		UDuckEnemyData* const* Found = UDuckContentRegistry::Get(World)->GetAllEnemies().FindByPredicate([](const UDuckEnemyData* Enemy) { return Enemy && Enemy->BehaviorType == EDuckEnemyBehavior::MoonbladeMantis; });
		if (UDuckEnemyData* Data = Found ? *Found : nullptr)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Other = World->SpawnActorDeferred<ADuckEnemyCharacter>(ADuckMiniboss::ClassFor(Data), FTransform(Set->Floor + FVector(0., 400., 110.)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Other->AutoPossessAI = EAutoPossessAI::Disabled;
			Other->InitializeEnemy(Data, 1.f);
			Other->FinishSpawning(FTransform(Set->Floor + FVector(0., 400., 110.)));
			Set->Other = Other;
		}
		Set->Camera = World->SpawnActor<ACameraActor>();
		Set->Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		APawn* Hero = PC->GetPawn();
		Hero->SetActorLocationAndRotation(Set->Floor + FVector(0., -330., 96.), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
		PC->GetHUD()->bShowHUD = false;
		PC->SetViewTarget(Set->Camera.Get());
	});
	const TPair<const TCHAR*, FVector> Sides[] = {{TEXT("1-front"), FVector(1150., 0., 280.)}, {TEXT("2-left"), FVector(450., -1150., 280.)}, {TEXT("3-back"), FVector(-1150., 0., 330.)}, {TEXT("4-right"), FVector(450., 1150., 280.)}};
	for (const auto& Side : Sides)
	{
		Step(.6f, [=]() { Look(Side.Value, FVector(0., 0., 205.), 50.f); });
		Step(.5f, [=]() { Shoot(Side.Key); });
	}
	Step(.5f, [=]()
	{
		if (Set->Other.IsValid()) Set->Other->Destroy();
		PC->GetPawn()->SetActorLocation(Set->Floor + FVector(-900., -1500., 96.), false, nullptr, ETeleportType::TeleportPhysics);
		Look(FVector(420., -270., 400.), FVector(10., 0., 335.), 46.f);
	});
	Step(.5f, [=]() { Shoot(TEXT("5-face")); });
	// As a hero sees him, near and far
	Step(.3f, [=]() { Look(FVector(1000., 150., 250.), FVector(0., 0., 190.), 90.f); });
	Step(.5f, [=]() { Shoot(TEXT("6-hero")); });
	Step(.3f, [=]() { Look(FVector(3200., 400., 250.), FVector(0., 0., 190.), 90.f); });
	Step(.5f, [=]() { Shoot(TEXT("7-far")); });

	// Each attack at the full wind-up, at the blow and after it
	struct FShot { const TCHAR* Name; ECrowPose Pose; float Duration; float At[3]; };
	static const FShot Shots[] = {
		{TEXT("CutRight"), ECrowPose::CutRight, .5f, {.4f, .5f, .58f}}, {TEXT("CutLeft"), ECrowPose::CutLeft, .46f, {.36f, .46f, .54f}}, {TEXT("Chop"), ECrowPose::Chop, .95f, {.8f, .95f, 1.1f}},
		{TEXT("Thrust"), ECrowPose::Thrust, .6f, {.5f, .66f, -1.f}}, {TEXT("Throw"), ECrowPose::Throw, .6f, {.48f, .66f, -1.f}}, {TEXT("Clap"), ECrowPose::Clap, .6f, {.48f, .64f, -1.f}},
		{TEXT("Gather"), ECrowPose::Gather, .35f, {.2f, .34f, -1.f}}, {TEXT("Roar"), ECrowPose::Roar, .7f, {.4f, .85f, -1.f}}, {TEXT("Worn"), ECrowPose::Worn, 0.f, {.7f, -1.f, -1.f}},
		{TEXT("Tumble"), ECrowPose::Tumble, 0.f, {.25f, -1.f, -1.f}}, {TEXT("Dive"), ECrowPose::Dive, .7f, {.6f, .95f, -1.f}}, {TEXT("Perch"), ECrowPose::Perch, 0.f, {.6f, -1.f, -1.f}}, {TEXT("Death"), ECrowPose::Death, 2.1f, {.4f, 1.2f, 1.95f}},
		{TEXT("Juggle"), ECrowPose::Juggle, .9f, {.45f, .78f, .97f}}, {TEXT("Seize"), ECrowPose::Seize, .7f, {.5f, .8f, -1.f}}, {TEXT("Cross"), ECrowPose::Cross, .6f, {.5f, .63f, .72f}}, {TEXT("Devour"), ECrowPose::Devour, .7f, {.33f, .55f, -1.f}},
		{TEXT("Hurl"), ECrowPose::Hurl, .85f, {.74f, .87f, 1.6f}}, {TEXT("Snatch"), ECrowPose::Snatch, .8f, {.7f, 1.06f, 1.3f}}, {TEXT("Claw"), ECrowPose::Claw, .55f, {.44f, .6f, -1.f}}, {TEXT("Conduct"), ECrowPose::Conduct, 0.f, {.4f, .7f, 1.1f}},
		{TEXT("Pull"), ECrowPose::Pull, .7f, {.6f, 1.3f, -1.f}}, {TEXT("Vanish"), ECrowPose::Vanish, .5f, {.42f, .66f, -1.f}}, {TEXT("Stuck"), ECrowPose::Stuck, 0.f, {.5f, .8f, 1.1f}},
		{TEXT("Point"), ECrowPose::Point, 1.1f, {.4f, 1.2f, -1.f}}, {TEXT("Sweep"), ECrowPose::Sweep, .8f, {.2f, .6f, .82f}}, {TEXT("Ascend"), ECrowPose::Ascend, .4f, {.3f, .9f, -1.f}}
	};
	Step(.1f, [=]() { Look(FVector(860., -660., 380.), FVector(40., 0., 205.), 56.f); });
	for (const FShot& Shot : Shots)
	{
		float Last = 0.f;
		Step(.35f, [=]() { if (Set->Crow.IsValid()) Set->Crow->Strike(0); });
		Step(.3f, [=]() { if (Set->Crow.IsValid()) Set->Crow->Strike(uint8(Shot.Pose), Shot.Duration); });
		for (int32 I = 0; I < 3 && Shot.At[I] > 0.f; ++I)
		{
			// A picture stalls the game, so wait for the time of the pose.
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
			{
				if (!Set->Crow.IsValid() || Set->Crow->GetPoseTime() < Shot.At[I] - .012f) return false;
				Shoot(FString::Printf(TEXT("pose-%s-%d"), Shot.Name, I));
				return true;
			}));
		}
	}
	// Walks and runs past the camera
	for (const float Speed : {320.f, 950.f})
	{
		Step(.4f, [=]() { if (Set->Crow.IsValid()) Set->Crow->Strike(0); });
		TSharedRef<float> Age = MakeShared<float>(0.f);
		TSharedRef<int32> Taken = MakeShared<int32>(0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
		{
			if (!Set->Crow.IsValid()) return true;
			*Age += World->GetDeltaSeconds();
			AActor* Actor = Set->Crow->GetOwner();
			Actor->SetActorLocationAndRotation(Set->Floor + FVector(-1300. + *Age * Speed, 0., 0.), FRotator::ZeroRotator);
			Look(FVector(-1300. + *Age * Speed + 300., -920., 270.), FVector(-1300. + *Age * Speed, 0., 205.), 50.f);
			if (*Age > .7f + .13f * *Taken && *Taken < 4) Shoot(FString::Printf(TEXT("%s-%d"), Speed > 500.f ? TEXT("run") : TEXT("walk"), (*Taken)++));
			return *Age > 1.9f;
		}));
	}
	Step(.5f, []() {});
	return true;
}

namespace
{
	using C = ECrowAttack;

	ADuckCrowKing* FindKing(UWorld* World)
	{
		TActorIterator<ADuckCrowKing> It(World);
		return It && !It->IsDead() ? *It : nullptr;
	}
	template <typename T> int32 CountOf(UWorld* World)
	{
		int32 Found = 0;
		for (TActorIterator<T> It(World); It; ++It) Found += IsValid(*It);
		return Found;
	}

	/** Walks out of every mark after a quarter of a second, and dashes only when walking is too slow. */
	struct FCrowDodger
	{
		TMap<TWeakObjectPtr<ADuckFoxMark>, float> Seen;
		float SinceDash = 9.f, SinceJump = 9.f;
		int32 Dashes = 0;

		/** Out to the nearer side. In the very middle always to the same hand, or two mirrored marks would hold a hero in place. */
		static FVector Aside(const FVector& Side, double Off)
		{
			const double Hand = FMath::Abs(Off) > 25. ? Off : FVector::DotProduct(Side, FVector(.37, .93, 0.));
			return Side * (Hand >= 0. ? 1. : -1.);
		}

		TMap<TWeakObjectPtr<ADuckCrowSpell>, float> Known;

		/** The big spells are not made of simple marks. Uses only what is lit up on the floor at this moment: rails, strokes, arms. */
		void Read(ADuckCrowSpell& Spell, ADuckPlayerCharacter& Hero, const FVector& Me, double Walk, float DeltaTime, FVector& Way, bool& bHurry)
		{
			if ((Known.FindOrAdd(&Spell) += DeltaTime) < .25f) return;
			const float Age = Spell.GetAge();
			FVector A, B;
			if (Spell.Kind == EDuckCrowSpell::Scythe)
			{
				// Off the rails that the blade comes along within the next moment
				const float Until = FMath::Min(Age + 1.15f, Spell.Back.IsEmpty() ? Spell.ReturnTime() : Spell.ReturnTime() + Spell.BackSeconds());
				const double Need = ADuckCrowSpell::ScytheWidth + 65.;
				double Least = Need;
				float When = 0.f;
				FVector Near = FVector::ZeroVector;
				for (float At = FMath::Max(Age, Spell.Delay); At < Until; At += .02f)
				{
					const FVector Place = Spell.GetBlade(At);
					if (FVector::Dist2D(Place, Me) >= Least) continue;
					if (!When) When = At;
					Least = FVector::Dist2D(Place, Me);
					Near = Place;
					A = (Spell.GetBlade(At + .02f) - Place).GetSafeNormal2D();
				}
				if (!When) return;
				const FVector Side(-A.Y, A.X, 0.);
				Way += Aside(Side, FVector::DotProduct(Me - Near, Side));
				bHurry |= Need - Least > (When - Age) * Walk;
			}
			else if (Spell.Kind == EDuckCrowSpell::Web)
			{
				for (int32 I = 0; I < ADuckCrowSpell::Strokes; ++I)
				{
					const float Left = ADuckCrowSpell::SnapTime(I) - Age;
					if (Left < 0.f || Left > ADuckCrowSpell::StrokeHeat - .1f || !Spell.GetStroke(I, A, B)) continue;
					const FVector Along = (B - A).GetSafeNormal2D(), Side(-Along.Y, Along.X, 0.);
					const double Off = FVector::DotProduct(Me - A, Side), Need = ADuckCrowSpell::StrokeWidth + 50.;
					if (FMath::Abs(Off) > Need) continue;
					// To the heart of the star, which no stroke crosses
					FVector Heart = FVector::ZeroVector;
					for (const auto& Point : Spell.Points) Heart += FVector(Point) / 5.;
					Way += Side * (FVector::DotProduct(Heart - A, Side) > 0. ? 1. : -1.);
					bHurry |= Need + FMath::Abs(Off) > Left * Walk;
				}
				// Not into the fence while it stands
				if (Age < ADuckCrowSpell::NooseStart && Way.IsNearlyZero()) for (int32 I = 0; I < 5; ++I) if (Spell.GetFence(I, Age, A, B))
				{
					const FVector Close = FMath::ClosestPointOnSegment(FVector(Me.X, Me.Y, A.Z), A, B);
					if (FVector::Dist2D(Close, Me) < 150.) Way += (Me - Close).GetSafeNormal2D();
				}
				// Over the fence when it comes
				if (Age > ADuckCrowSpell::NooseStart + ADuckCrowSpell::NooseWarn) for (int32 I = 0; I < 5; ++I) if (Spell.GetFence(I, Age, A, B))
				{
					const FVector Close = FMath::ClosestPointOnSegment(FVector(Me.X, Me.Y, A.Z), A, B);
					if (FVector::Dist2D(Close, Me) < 210. && SinceJump > .9f) { Hero.Jump(); SinceJump = 0.f; }
				}
			}
			else if (Spell.Kind == EDuckCrowSpell::Storm)
			{
				if (Age > ADuckCrowSpell::StormSeconds) return;
				// Along with the gap, a few steps from the eye
				const FVector To = Me - Spell.GetActorLocation(), Out = To.GetSafeNormal2D(), Round(-Out.Y, Out.X, 0.);
				const double Radius = To.Size2D();
				double Gap = 10.;
				for (int32 I = 0; I < ADuckCrowSpell::Arms; ++I)
				{
					const double Off = FMath::FindDeltaAngleRadians(float(FMath::Atan2(To.Y, To.X)), Spell.GetArm(I, Radius, Age) + UE_PI / ADuckCrowSpell::Arms);
					if (FMath::Abs(Off) < FMath::Abs(Gap)) Gap = Off;
				}
				if (FMath::Abs(Gap) > .12) Way += Round * (Gap > 0. ? 1. : -1.);
				// Off the circle of a scythe that comes the other way
				for (int32 I = 0; I < ADuckCrowSpell::Saws; ++I) for (float In = 0.f; In < .9f && Age + In > ADuckCrowSpell::StormRise - .6f; In += .05f)
				{
					const double Need = ADuckCrowSpell::SawWidth + 75.;
					if (FVector::Dist2D(Spell.GetSaw(I, Age + In, Spell.Orbit), Me + Hero.GetVelocity() * In) > Need) continue;
					const double Off = Radius - Spell.Orbit;
					// Inward if there is room: further out nobody keeps up with the gap.
					const bool bIn = Radius > 620. ? Off < 90. : Radius > 480. && Off < -25.;
					Way += Out * (bIn ? -2.5 : 2.5);
					bHurry |= Need - FMath::Abs(Off) > In * Walk;
					break;
				}
				if (Radius > 800.) Way -= Out * .8;
				if (Radius < 560.) Way += Out * .8;
			}
			// Nobody waits for a shadow to settle. Keep running from it, and it stops a little behind.
			else if (Spell.Kind == EDuckCrowSpell::Night && Spell.Grown >= 0.f && FVector::Dist2D(Me, FVector(Spell.Spot)) < 700.) Way += (Me - FVector(Spell.Spot)).GetSafeNormal2D(1., FVector(.37, .93, 0.));
		}

		void Think(ADuckPlayerCharacter& Hero, float DeltaTime)
		{
			const FVector Me = Hero.GetCharacterMovement()->GetActorFeetLocation();
			const double Walk = Hero.GetCharacterMovement()->MaxWalkSpeed * .85;
			FVector Way = FVector::ZeroVector;
			bool bHurry = false;
			SinceDash += DeltaTime;
			SinceJump += DeltaTime;
			for (TActorIterator<ADuckCrowSpell> It(Hero.GetWorld()); It; ++It) Read(**It, Hero, Me, Walk, DeltaTime, Way, bHurry);
			for (TActorIterator<ADuckFoxMark> It(Hero.GetWorld()); It; ++It)
			{
				if (It->Shape == EDuckFoxMarkShape::Wave)
				{
					// Over the wave just before it arrives
					const double Gap = FVector::Dist2D(Me, It->GetCenter()) - It->GetRadius();
					// Whoever runs from it has more time, and jumps later.
					const double Closing = (It->Length - It->Width) / FMath::Max(.1f, It->Duration) - FVector::DotProduct(Hero.GetVelocity(), (Me - It->GetCenter()).GetSafeNormal2D());
					if (Gap > 0. && Gap < .274 * Closing && SinceJump > .5f) { Hero.Jump(); SinceJump = 0.f; }
					continue;
				}
				if ((Seen.FindOrAdd(*It) += DeltaTime) < .25f) continue;
				const FVector Ahead = It->GetActorForwardVector(), To = Me - It->GetActorLocation();
				const double Left = FMath::Max(0.f, It->Duration - It->GetAge());
				if (It->Shape == EDuckFoxMarkShape::Lane)
				{
					const FVector Side(-Ahead.Y, Ahead.X, 0.);
					const double Off = FVector::DotProduct(To, Side), Along = FVector::DotProduct(To, Ahead), Need = It->Width + 70.;
					if (Along < -100. || Along > It->Length + 100. || FMath::Abs(Off) > Need) continue;
					Way += Aside(Side, Off);
					bHurry |= Need - FMath::Abs(Off) > Left * Walk;
				}
				else if (It->Shape == EDuckFoxMarkShape::Fan)
				{
					if (To.Size2D() > It->Length + 50.) continue;
					if (It->Width < 180.f && To.Size2D() > 90. && FVector::DotProduct(To.GetSafeNormal2D(), Ahead) < FMath::Cos(FMath::DegreesToRadians(It->Width + 6.f))) continue;
					if (It->Width < 60.f)
					{
						// A narrow one is left sideways.
						const FVector Side(-Ahead.Y, Ahead.X, 0.);
						const double Off = FVector::DotProduct(To, Side);
						Way += Aside(Side, Off);
						bHurry |= To.Size2D() * FMath::Tan(FMath::DegreesToRadians(It->Width + 6.f)) - FMath::Abs(Off) > Left * Walk;
						continue;
					}
					Way += To.GetSafeNormal2D();
					bHurry |= It->Length + 50. - To.Size2D() > Left * Walk;
				}
			}
			for (TActorIterator<ADuckCrowSun> It(Hero.GetWorld()); It; ++It)
			{
				const FVector To = Me - It->GetActorLocation();
				// Round the fire on the floor
				if (It->Kind == EDuckCrowSun::Fall) for (const FDuckSunDrop& Drop : It->Drops)
				{
					const FVector Off = Me - FVector(Drop.Place);
					if (It->IsBurning(Drop, It->GetAge()) && Off.Size2D() < ADuckCrowSun::BurnRadius + 70.) Way += Off.GetSafeNormal2D() * 1.3;
				}
				// A hand of light: run ahead of it, and dash through it when it has caught up.
				if (It->Kind == EDuckCrowSun::Dial) for (int32 I = 0; I < It->Hands; ++I)
				{
					const float Left = It->GetArrival(I, Me);
					if (Left > .9f || It->GetAge() < .25f) continue;
					const FVector On = FVector(-To.Y, To.X, 0.).GetSafeNormal2D() * It->GetHandWay(I);
					if (Left > .14f) { if (To.Size2D() * FMath::DegreesToRadians(It->Rate) < Walk) Way += On; continue; }
					Way = -On;
					bHurry = true;
					break;
				}
			}
			if (Way.IsNearlyZero()) return;
			Hero.AddMovementInput(Way.GetSafeNormal2D(), 1.f);
			if (!bHurry || SinceDash < .4f || Hero.GetDashCharges() <= 0) return;
			SinceDash = 0.f;
			++Dashes;
			const auto* PS = Hero.GetPlayerState<ADuckPlayerState>();
			Hero.GetDuckASC()->TryActivateAbilityByClass(TSubclassOf<UGameplayAbility>(PS->GetSelectedClass()->UtilityAbility.Get()), true);
		}
	};

	/** For duets whose answer is a place, not a way out: looks at the floor as a player does, and walks to the nearest spot that is
	 *  outside every mark, off the line of the scythe and inside the light. Reacts as late as the other one. */
	struct FShadowDodger
	{
		TMap<TWeakObjectPtr<AActor>, float> Seen;
		float SinceDash = 9.f, SinceJump = 9.f;
		int32 Dashes = 0;

		void Think(ADuckPlayerCharacter& Hero, float DeltaTime)
		{
			UWorld* World = Hero.GetWorld();
			const FVector Me = Hero.GetCharacterMovement()->GetActorFeetLocation();
			const double Walk = Hero.GetCharacterMovement()->MaxWalkSpeed * .85;
			SinceDash += DeltaTime;
			SinceJump += DeltaTime;
			// Over a wave just before it arrives, wherever he walks
			for (TActorIterator<ADuckFoxMark> It(World); It; ++It) if (It->Shape == EDuckFoxMarkShape::Wave)
			{
				const double Gap = FVector::Dist2D(Me, It->GetCenter()) - It->GetRadius();
				const double Closing = (It->Length - It->Width) / FMath::Max(.1f, It->Duration) - FVector::DotProduct(Hero.GetVelocity(), (Me - It->GetCenter()).GetSafeNormal2D());
				if (Gap > 0. && Gap < .274 * Closing && SinceJump > .5f) { Hero.Jump(); SinceJump = 0.f; }
			}
			TArray<const ADuckFoxMark*> Marks;
			double Left = 9.;
			for (TActorIterator<ADuckFoxMark> It(World); It; ++It) if (It->Shape != EDuckFoxMarkShape::Wave && (Seen.FindOrAdd(*It) += DeltaTime) > .25f && It->GetAge() < It->Duration + .03f) Marks.Add(*It);		// What has struck only fades.
			TActorIterator<ADuckCrowScythe> Scythe(World);
			TActorIterator<ADuckCrowGloom> Gloom(World);
			const bool bScythe = Scythe && (Seen.FindOrAdd(*Scythe) += DeltaTime) > .25f, bGloom = Gloom && (Seen.FindOrAdd(*Gloom) += DeltaTime) > .25f;
			bool bLight = bGloom;
			auto IsFree = [&](const FVector& Spot)
			{
				for (const ADuckFoxMark* Mark : Marks)
				{
					const FVector To = Spot - Mark->GetActorLocation(), Ahead = Mark->GetActorForwardVector();
					if (Mark->Shape == EDuckFoxMarkShape::Lane)
					{
						const double Along = FVector::DotProduct(To, Ahead), Off = FMath::Abs(FVector::DotProduct(To, FVector(-Ahead.Y, Ahead.X, 0.)));
						if (Along > -100. && Along < Mark->Length + 100. && Off < Mark->Width + 60.) return false;
					}
					else if (Mark->Shape == EDuckFoxMarkShape::Fan && To.Size2D() < Mark->Length + 50.)
					{
						const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(To.GetSafeNormal2D(), Ahead), -1., 1.)));
						if (To.Size2D() < 120. || Angle < Mark->Width + 9.) return false;
					}
				}
				FVector A, B;
				if (bScythe && Scythe->GetLine(A, B) && FMath::PointDistToSegment(FVector(Spot.X, Spot.Y, 0.), FVector(A.X, A.Y, 0.), FVector(B.X, B.Y, 0.)) < ADuckCrowScythe::HalfWidth + 80.) return false;
				return !bLight || Gloom->IsLit(Spot, -45.f);
			};
			if (IsFree(Me)) return;
			for (const ADuckFoxMark* Mark : Marks) Left = FMath::Min(Left, double(Mark->Duration - Mark->GetAge()));
			for (double Far = 50.; Far < 1700.; Far += 50.) for (int32 I = 0; I < 24; ++I)
			{
				// No clear spot in the light that one can walk to in time: a step out of the feather's way, then back. The bite is slower.
				if (bLight && !Marks.IsEmpty() && Far > FMath::Max(0., Left) * Walk) { bLight = false; Far = 50.; }
				const FVector Way = FRotator(0., I * 15., 0.).Vector();
				if (!IsFree(Me + Way * Far)) continue;
				Hero.AddMovementInput(Way, 1.f);
				if (Far < FMath::Max(0., Left) * Walk || Left > 8. || SinceDash < .4f || Hero.GetDashCharges() <= 0) return;
				SinceDash = 0.f;
				++Dashes;
				const auto* PS = Hero.GetPlayerState<ADuckPlayerState>();
				Hero.GetDuckASC()->TryActivateAbilityByClass(TSubclassOf<UGameplayAbility>(PS->GetSelectedClass()->UtilityAbility.Get()), true);
				return;
			}
		}
	};
	bool IsShadow(C Attack) { return Attack == C::Juggle || Attack == C::Mirror || Attack == C::Devour; }

	struct FCrowCase { const TCHAR* Name; C Attack; double Distance; bool bAnswer; };

	/** One attack against a hero who stands still, or against one who answers the marks. */
	class FCrowCaseCommand : public IAutomationLatentCommand
	{
	public:
		FCrowCaseCommand(FAutomationTestBase* InTest, UWorld* InWorld, const FCrowCase& InCase, const FString& InOutput) : Test(InTest), World(InWorld), Case(InCase), Output(InOutput) {}
		virtual ~FCrowCaseCommand() override { if (Watched.IsValid()) Watched->OnDamageTaken.Remove(Listener); }

		virtual bool Update() override
		{
			auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn());
			ADuckCrowKing* King = FindKing(World);
			if (!Hero || !King) { Test->AddError(TEXT("The hero or the king is missing")); return true; }
			const FString Name = FString(Case.Name) + (Case.bAnswer ? TEXT(", answered") : TEXT(", ignored"));
			const FVector Floor = World->GetAuthGameMode<ADuckGameMode>()->GetWorldBuilder()->BossArenaCenter - FVector(0., 0., 140.);
			auto* Stats = Hero->GetDuckAttributeSet();
			const float DeltaTime = World->GetDeltaSeconds();
			// One feather stands beside them and joins his cuts.
			const bool bLashed = FCString::Stricmp(Case.Name, TEXT("Lashed")) == 0;
			// Walks out of the star as soon as it hangs
			if (!bLeft && FCString::Stricmp(Case.Name, TEXT("WebOut")) == 0 && King->GetSpell() && King->GetSpell()->Kind == EDuckCrowSpell::Web)
			{
				bLeft = true;
				const FVector Star = King->GetSpell()->GetActorLocation();
				Hero->SetActorLocation(Star + (Floor - Star).GetSafeNormal2D().RotateAngleAxis(90., FVector::UpVector) * 1250. + FVector(0., 0., 96.), false, nullptr, ETeleportType::TeleportPhysics);
			}
			if (Age == 0.f)
			{
				King->SetActorLocation(Floor + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.), false, nullptr, ETeleportType::TeleportPhysics);
				Hero->SetActorLocation(Floor + FVector(-Case.Distance, 0., 96.), false, nullptr, ETeleportType::TeleportPhysics);
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				Hero->RefillDashCharges();
				World->GetFirstPlayerController()->SetControlRotation(FRotator(-10.f, 0.f, 0.f));
				Watched = Stats;
				Listener = Stats->OnDamageTaken.AddLambda([this](AActor*, float Damage, bool, FVector) { if (Age > .0f) Hits.Add(Damage); });
				const bool bStarted = bLashed ? King->ForceRoad(Floor + FVector(-Case.Distance - 250., 650., 0.), C::Chain) : Case.Attack == C::Road ? King->ForceRoad(Floor + FVector(-Case.Distance, 330., 0.)) : King->ForceAttack(int32(Case.Attack));
				if (!Test->TestTrue(Name + TEXT(" starts"), bStarted)) return true;
			}
			++Frames;
			Age += FMath::Max(DeltaTime, KINDA_SMALL_NUMBER);
			Hero->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
			if (Case.bAnswer && IsShadow(Case.Attack)) ShadowDodger.Think(*Hero, DeltaTime);
			else if (Case.bAnswer) Dodger.Think(*Hero, DeltaTime);
			bHint |= World->GetGameState<ADuckGameState>()->BossGimmickPrompt.Contains(TEXT("·"));
			Most = FMath::Max(Most, King->GetRoads().Num());
			bFlew |= !King->IsArmed();
			static const float Times[] = {.45f, .9f, 1.35f, 1.9f, 2.5f, 3.2f, 4.f, 5.f};
			if (!Case.bAnswer && FParse::Param(FCommandLine::Get(), TEXT("DuckShots")) && Shot < UE_ARRAY_COUNT(Times) && Age > Times[Shot])
				FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("fight-%s-%d.png"), Case.Name, Shot++), true, false);
			if (King->GetCrowAttack() == Case.Attack && Age < 15.f) return false;
			FString List;
			for (float Hit : Hits) List += FString::Printf(TEXT(" %.0f"), Hit);
			UE_LOG(LogTemp, Display, TEXT("CROWCASE %s: %.2f s, hits:%s, dashes %d, %.0f frames a second"), *Name, Age, List.IsEmpty() ? TEXT(" none") : *List, Dodger.Dashes + ShadowDodger.Dashes, Frames / FMath::Max(.1f, Age));
			Test->TestTrue(Name + TEXT(" comes to an end"), Age < 15.f);
			Test->TestTrue(Name + TEXT(" shows a hint"), bHint);
			if (Case.bAnswer) Test->TestEqual(Name + TEXT(": nothing hits"), Hits.Num(), 0);
			else Test->TestTrue(Name + TEXT(": it hits"), Hits.Num() > 0);
			// In the last phase his afterimage repeats them.
			if (Case.Attack == C::Chain && !Case.bAnswer && King->BossPhase == 4) Test->TestTrue(TEXT("All three cuts and their echo hit whoever stands still"), Hits.Num() > 3);
			else if (bLashed && !Case.bAnswer) Test->TestTrue(TEXT("The feather strikes too"), Hits.Num() > 3);
			else if (Case.Attack == C::Chain && !Case.bAnswer) Test->TestEqual(TEXT("All three cuts hit whoever stands still"), Hits.Num(), 3);
			if (IsShadow(Case.Attack))
			{
				Test->TestEqual(Name + TEXT(" cleans up"), CountOf<ADuckCrowScythe>(World) + CountOf<ADuckCrowGloom>(World), 0);
				Test->TestTrue(Name + TEXT(": both stand there again"), King->GetShade() && !King->GetShade()->GetBody()->IsGone() && !King->GetBody()->IsGone());
			}
			if (Case.Attack == C::Road) Test->TestTrue(TEXT("One feather never waits for a missing second trip"), Age < 2.f);
			if (!Case.bAnswer && (Case.Attack == C::Pincer || Case.Attack == C::Scissors || Case.Attack == C::Carousel))
			{
				if (auto* Shade = King->GetShade()) Test->TestTrue(Name + TEXT(" ends with separate targets"), King->GetHorizontalDistanceTo(Shade) >= 800.f);
				else Test->AddError(TEXT("The second self disappeared during a duet"));
			}
			if (Case.Attack == C::Reaper)
			{
				Test->TestTrue(Name + TEXT(": the blade leaves his hand and comes back to it"), bFlew && King->IsArmed());
				if (!Case.bAnswer) Test->TestTrue(Name + TEXT(": it has to be dodged twice"), Hits.Num() >= 2);
			}
			if (Case.Attack == C::Web) Test->TestEqual(Name + TEXT(": five feathers stand"), Most, 5);
			if (Case.Attack == C::Plant) Test->TestTrue(TEXT("Feathers stay in the floor"), Most >= 2);
			return true;
		}

	private:
		FAutomationTestBase* Test;
		UWorld* World;
		FCrowCase Case;
		FString Output;
		FCrowDodger Dodger;
		FShadowDodger ShadowDodger;
		TArray<float> Hits;
		TWeakObjectPtr<UDuckAttributeSet> Watched;
		FDelegateHandle Listener;
		float Age = 0.f;
		int32 Shot = 0, Most = 0, Frames = 0;
		bool bLeft = false;
		bool bHint = false, bFlew = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckCrowKingTest, "Duck.Boss.Crow",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

/** Every attack with and without an answer, feathers that break, phases in order, and nothing left behind. */
bool FDuckCrowKingTest::RunTest(const FString& Parameters)
{
	FString Output;
	UWorld* World = CrowWorld(*this, Output);
	if (!World) return false;
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();
	auto Step = [](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto GetHero = [World]() { return Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn()); };
	auto Hit = [=](AActor* Target, float Damage) { GetHero()->GetDuckASC()->ApplyDamageToTarget(Target, Damage, 0.f, DuckTags::Damage_Physical, 0.f, GetHero()); };

	TestTrue(TEXT("The last stage is his"), ADuckBossCharacter::GetStageBossClass(5) == ADuckCrowKing::StaticClass());
	Mode->StartSinglePlayerRun(0);
	Step(.5f, [=]() { Mode->StartStage(5); });
	Step(1.f, [=]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		Mode->ActivateBossPortal();
	});
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]() { return State->StagePhase == EDuckStagePhase::BossFight && FindKing(World); },
		[this]() { AddError(TEXT("The king never came")); return true; }, 15.f));
	Step(.3f, []() {});

	// New attacks per part of the fight. Each part keeps to its own list.
	static const TArray<FCrowCase> BladeOne = {
		{TEXT("Reaper"), C::Reaper, 950., false}, {TEXT("Reaper"), C::Reaper, 950., true}, {TEXT("Reaper"), C::Reaper, 350., true},
		{TEXT("Web"), C::Web, 900., false}, {TEXT("Web"), C::Web, 900., true},
		{TEXT("WebOut"), C::Web, 900., false}, {TEXT("WebOut"), C::Web, 900., true},
		{TEXT("Lashed"), C::Chain, 700., false}, {TEXT("Lashed"), C::Chain, 700., true}
	};
	static const TArray<FCrowCase> BladeTwo = {
		{TEXT("Maelstrom"), C::Maelstrom, 1000., false}, {TEXT("Maelstrom"), C::Maelstrom, 1000., true},
		{TEXT("Nightfall"), C::Nightfall, 800., false}, {TEXT("Nightfall"), C::Nightfall, 800., true}
	};
	static const TArray<FCrowCase> ShadowCases = {
		{TEXT("Juggle"), C::Juggle, 800., false}, {TEXT("Juggle"), C::Juggle, 800., true},
		{TEXT("Mirror"), C::Mirror, 800., false}, {TEXT("Mirror"), C::Mirror, 800., true},
		{TEXT("Devour"), C::Devour, 900., false}, {TEXT("Devour"), C::Devour, 900., true}
	};
	static const TArray<FCrowCase> DawnCases = {
		{TEXT("Sundial"), C::Sundial, 700., false}, {TEXT("Sundial"), C::Sundial, 700., true}, {TEXT("Sundial"), C::Sundial, 420., true},
		{TEXT("Wings"), C::Wings, 700., false}, {TEXT("Wings"), C::Wings, 700., true},
		{TEXT("Sunfall"), C::Sunfall, 700., false}, {TEXT("Sunfall"), C::Sunfall, 700., true}
	};
	// -DuckCrowCase=Reaper,Web plays only these
	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("DuckCrowCase="), Only, false);
	auto Play = [=, this](const FCrowCase& Case)
	{
		TArray<FString> Names;
		Only.ParseIntoArray(Names, TEXT(","));
		if (Case.Name && (Names.IsEmpty() || Names.Contains(Case.Name))) ADD_LATENT_AUTOMATION_COMMAND(FCrowCaseCommand(this, World, Case, Output));
	};
	static const FCrowCase Later[3][8] = {
		{{TEXT("Dive"), C::Dive, 1000., false}, {TEXT("Dive"), C::Dive, 1000., true}, {TEXT("Rows"), C::Rows, 1200., false}, {TEXT("Rows"), C::Rows, 1200., true}},
		{{TEXT("Pincer"), C::Pincer, 800., false}, {TEXT("Pincer"), C::Pincer, 800., true}, {TEXT("Scissors"), C::Scissors, 900., false}, {TEXT("Scissors"), C::Scissors, 900., true},
			{TEXT("Carousel"), C::Carousel, 900., false}, {TEXT("Carousel"), C::Carousel, 900., true}},
		{{TEXT("Sunburst"), C::Sunburst, 700., false}, {TEXT("Sunburst"), C::Sunburst, 700., true}, {TEXT("DawnChain"), C::Chain, 700., false}, {TEXT("DawnChain"), C::Chain, 700., true}}};
	static const FCrowCase Cases[] = {
		{TEXT("Chain"), C::Chain, 700., false}, {TEXT("Chain"), C::Chain, 700., true}, {TEXT("Chain"), C::Chain, 300., true},
		{TEXT("Plant"), C::Plant, 900., false}, {TEXT("Plant"), C::Plant, 900., true},
		{TEXT("Road"), C::Road, 1400., false}, {TEXT("Road"), C::Road, 1400., true},
		{TEXT("Lunge"), C::Lunge, 1100., false}, {TEXT("Lunge"), C::Lunge, 1100., true},
		{TEXT("Clap"), C::Clap, 250., false}, {TEXT("Clap"), C::Clap, 250., true}
	};
	for (const FCrowCase& Case : Cases) Play(Case);
	for (const FCrowCase& Case : BladeOne) Play(Case);

	// A feather that falls takes its threads along: two strokes of the star and two sides of the fence.
	Step(.2f, [=, this]() { if (ADuckCrowKing* King = FindKing(World)) TestTrue(TEXT("He weaves"), King->ForceAttack(int32(C::Web))); });
	Step(1.8f, [=, this]()
	{
		ADuckCrowKing* King = FindKing(World);
		ADuckCrowSpell* Web = King ? King->GetSpell() : nullptr;
		if (!TestNotNull(TEXT("There is a web"), Web) || !TestEqual(TEXT("It hangs on five feathers"), King->GetRoads().Num(), 5)) return;
		King->GetRoads()[0]->Break();
	});
	Step(.1f, [=, this]()
	{
		ADuckCrowKing* King = FindKing(World);
		const ADuckCrowSpell* Web = King ? King->GetSpell() : nullptr;
		if (!Web) return;
		FVector A, B;
		int32 Strokes = 0, Sides = 0;
		for (int32 I = 0; I < 5; ++I)
		{
			Strokes += Web->GetStroke(I, A, B);
			Sides += Web->GetFence(I, 1.f, A, B);
		}
		TestEqual(TEXT("Three strokes are left"), Strokes, 3);
		TestEqual(TEXT("Three sides are left"), Sides, 3);
	});
	// Left to himself he shows what he can do early, and never the same twice in a row.
	auto Watch = [=, this](TArray<C> Wanted, float Most)
	{
		if (!Only.IsEmpty() && !Only.Contains(TEXT("Watch"))) return;
		TSharedRef<TArray<C>> Seen = MakeShared<TArray<C>>();
		TSharedRef<TPair<float, C>> Now = MakeShared<TPair<float, C>>(0.f, C::None);
		Step(.1f, [=]() { if (ADuckCrowKing* King = FindKing(World)) King->ForceAttack(int32(C::Clap)); });
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			ADuckCrowKing* King = FindKing(World);
			auto* Hero = GetHero();
			if (!King || !Hero) return true;
			Hero->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Hero->GetDuckAttributeSet()->GetMaxHealth());
			Now->Key += World->GetDeltaSeconds();
			if (King->GetCrowAttack() != Now->Value)
			{
				Now->Value = King->GetCrowAttack();
				if (Now->Value != C::None)
				{
					if (!Seen->IsEmpty()) TestTrue(TEXT("Never the same twice in a row"), Seen->Last() != Now->Value);
					Seen->Add(Now->Value);
				}
			}
			const bool bAll = !Wanted.ContainsByPredicate([&](C One) { return !Seen->Contains(One); });
			if (!bAll && Now->Key < Most) return false;
			FString List;
			for (C One : *Seen) List += FString::Printf(TEXT(" %d"), int32(One));
			UE_LOG(LogTemp, Display, TEXT("CROWWATCH phase %d, %.1f s:%s"), King->BossPhase, Now->Key, *List);
			TestTrue(TEXT("All his great attacks come early in the phase"), bAll);
			return true;
		}));
	};
	Watch({C::Reaper, C::Web}, 38.f);

	// A feather takes three blows. Broken while he is on his way, it throws him to the ground.
	Step(.2f, [=, this]()
	{
		ADuckCrowKing* King = FindKing(World);
		if (!King || !GetHero()) return;
		const FVector Floor = Mode->GetWorldBuilder()->BossArenaCenter - FVector(0., 0., 140.);
		King->SetActorLocation(Floor + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.), false, nullptr, ETeleportType::TeleportPhysics);
		GetHero()->SetActorLocation(Floor + FVector(-1400., 0., 96.), false, nullptr, ETeleportType::TeleportPhysics);
		TestTrue(TEXT("He sets out"), King->ForceRoad(Floor + FVector(-1400., 330., 0.)));
	});
	for (int32 Blow = 0; Blow < 3; ++Blow) Step(.13f, [=, this]()
	{
		ADuckCrowKing* King = FindKing(World);
		const auto Roads = King ? King->GetRoads() : TArray<ADuckCrowRoad*>();
		if (!TestEqual(TEXT("The feather stands until the third blow"), Roads.Num(), 1)) return;
		Hit(Roads[0], 50.f);
		if (Blow == 2) TestEqual(TEXT("Then it is gone"), King->GetRoads().Num(), 0);
	});
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]() { ADuckCrowKing* King = FindKing(World); return !King || King->GetBody()->GetPose() == uint8(ECrowPose::Tumble); },
		[this]() { AddError(TEXT("He did not fall")); return true; }, 3.f));
	Step(.6f, [=, this]()
	{
		ADuckCrowKing* King = FindKing(World);
		if (!King) return;
		TestTrue(TEXT("He lies there, and can be hit"), !King->IsBurrowed() && State->BossGimmickPrompt.Contains(TEXT("WORN OUT")));
		if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) FScreenshotRequest::RequestScreenshot(Output / TEXT("fight-Fallen.png"), true, false);
	});

	// No blow skips a phase.
	for (int32 Phase = 2; Phase <= 4; ++Phase)
	{
		Step(.3f, [=, this]()
		{
			ADuckCrowKing* King = FindKing(World);
			if (!King) return;
			// In the third phase the crown decides who can be hurt.
			ADuckEnemyCharacter* Crowned = King->GetCrowned();
			for (int32 I = 0; I < 3; ++I) Hit(Crowned ? Crowned : King, 1.e7f);
			static const float Starts[] = {.70f, .45f, .18f};
			TestFalse(TEXT("A huge blow does not end it"), King->IsDead());
			TestEqual(TEXT("It stops where the next phase starts"), King->GetHealthPercent(), Starts[Phase - 2], .002f);
		});
		Step(.15f, [=, this]()
		{
			if (ADuckCrowKing* King = FindKing(World))
			{
				TestEqual(TEXT("Phases come in order"), King->BossPhase, Phase);
				TestEqual(TEXT("Nothing of the last phase is left"), CountOf<ADuckFoxMark>(World) + CountOf<ADuckCrowRoad>(World) + CountOf<ADuckCrowSwarm>(World) + CountOf<ADuckCrowSpell>(World) + CountOf<ADuckCrowShade>(World) + CountOf<ADuckCrowScythe>(World) + CountOf<ADuckCrowGloom>(World), 0);
			}
		});
		if (Phase == 4 && FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) for (int32 I = 0; I < 2; ++I)
			Step(.1f, [=]()
			{
				if (const ADuckCrowKing* King = FindKing(World)) World->GetFirstPlayerController()->SetControlRotation((King->GetActorLocation() - GetHero()->GetActorLocation()).GetSafeNormal2D().Rotation());
				FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("fight-Swallow-%d.png"), I), true, false);
			});
		if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) Step(.8f, [=]()
		{
			ADuckCrowKing* King = FindKing(World);
			if (!King) return;
			// Seen from a few steps away
			const FVector Back = (GetHero()->GetActorLocation() - King->GetActorLocation()).GetSafeNormal2D() * 900.;
			GetHero()->SetActorLocation(King->GetActorLocation() + Back, false, nullptr, ETeleportType::TeleportPhysics);
			World->GetFirstPlayerController()->SetControlRotation((-Back).Rotation());
		});
		if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) Step(.15f, [=]() { FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("fight-Entrance-%d.png"), Phase), true, false); });
		// Nothing hurts him during an entrance. It has to end by itself.
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]()
		{
			const ADuckCrowKing* King = FindKing(World);
			return !King || !King->GetAbilitySystemComponent()->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
		}, [=, this]() { AddError(FString::Printf(TEXT("He stays untouchable in phase %d"), Phase)); return true; }, 6.f));
		Step(.1f, [=, this]()
		{
			if (Phase != 3) return;
			auto* King = FindKing(World);
			TestTrue(TEXT("The split opens at least nine metres apart"), King && King->GetShade() && King->GetHorizontalDistanceTo(King->GetShade()) >= 900.f);
		});
		if (Phase == 3)
		{
			// Only blows on the crowned one count, before and after the crown has flown.
			TSharedRef<float> Health = MakeShared<float>(0.f);
			auto TryBoth = [=, this](bool bShadeCrowned)
			{
				ADuckCrowKing* King = FindKing(World);
				ADuckCrowShade* Shade = King ? King->GetShade() : nullptr;
				if (!TestNotNull(TEXT("He has a second self"), Shade)) return;
				ADuckEnemyCharacter* Crowned = bShadeCrowned ? static_cast<ADuckEnemyCharacter*>(Shade) : King;
				ADuckEnemyCharacter* Other = bShadeCrowned ? static_cast<ADuckEnemyCharacter*>(King) : Shade;
				TestTrue(TEXT("The right one wears the crown"), King->GetCrowned() == Crowned);
				*Health = King->AttributeSet->GetHealth();
				Hit(Other, 40.f);
				TestEqual(TEXT("A blow on the other does nothing"), King->AttributeSet->GetHealth(), *Health);
				Hit(Crowned, 40.f);
				TestTrue(TEXT("A blow on the crowned one counts"), King->AttributeSet->GetHealth() < *Health);
			};
			Step(.1f, [=]() { TryBoth(false); });
			Step(.1f, [=, this]() { if (ADuckCrowKing* King = FindKing(World)) TestTrue(TEXT("He throws the crown"), King->ForceAttack(int32(C::Swap))); });
			for (int32 I = 0; I < 3; ++I) Step(.3f, [=]() { if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("fight-Swap-%d.png"), I), true, false); });
			Step(.2f, [=, this]()
			{
				auto* King = FindKing(World);
				TestTrue(TEXT("The crown reaches the other head within 1.1 seconds"), King && King->GetShade() && King->GetCrowned() == King->GetShade());
			});
			Step(.5f, [=]()
			{
				TryBoth(true);
				if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) FScreenshotRequest::RequestScreenshot(Output / TEXT("fight-Swap-3.png"), true, false);
			});
		}
		if (Phase == 4)
		{
			// Blows shake a spark out of him. Whoever picks it up fells him with the next blow, and one ray goes out.
			TSharedRef<float> Health = MakeShared<float>(0.f);
			Step(.1f, [=, this]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (!King) return;
				TestEqual(TEXT("Four rays feed him"), King->GetRays(), ADuckCrowDawn::MostRays);
				TestTrue(TEXT("He attacks"), King->ForceAttack(int32(C::Sunburst)));
				Hit(King, King->AttributeSet->GetMaxHealth() * .02f);
				TestEqual(TEXT("A spark falls"), King->GetSparks().Num(), 1);
			});
			Step(.7f, [=]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (!King || King->GetSparks().IsEmpty()) return;
				if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) FScreenshotRequest::RequestScreenshot(Output / TEXT("fight-Spark-0.png"), true, false);
			});
			Step(.1f, [=]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (King && !King->GetSparks().IsEmpty()) GetHero()->SetActorLocation(King->GetSparks()[0]->GetActorLocation() + FVector(0., 0., 96.), false, nullptr, ETeleportType::TeleportPhysics);
			});
			Step(.2f, [=, this]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (!King || !TestEqual(TEXT("The spark is still there"), King->GetSparks().Num(), 1)) return;
				TestTrue(TEXT("The hero carries it"), King->GetSparks()[0]->Carrier == GetHero());
				if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) FScreenshotRequest::RequestScreenshot(Output / TEXT("fight-Spark-1.png"), true, false);
				*Health = King->AttributeSet->GetHealth();
			});
			Step(.1f, [=]() { if (ADuckCrowKing* King = FindKing(World)) Hit(King, 10.f); });
			Step(.25f, [=, this]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (!King) return;
				TestEqual(TEXT("One ray went out"), King->GetRays(), ADuckCrowDawn::MostRays - 1);
				TestEqual(TEXT("The spark is spent"), King->GetSparks().Num(), 0);
				TestTrue(TEXT("He is down"), King->GetAttack() == 0 && King->GetBody()->GetPose() == uint8(ECrowPose::Worn));
				TestTrue(TEXT("It hurt"), King->AttributeSet->GetHealth() < *Health - King->AttributeSet->GetMaxHealth() * .01f);
				if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) FScreenshotRequest::RequestScreenshot(Output / TEXT("fight-Spark-2.png"), true, false);
			});
		}
		for (const FCrowCase& Case : Later[Phase - 2]) Play(Case);
		if (Phase == 2) Watch({C::Maelstrom, C::Nightfall}, 38.f);
		if (Phase == 4) Step(.1f, [=]() { if (ADuckCrowKing* King = FindKing(World)) King->ForceRays(4); });
		for (const FCrowCase& Case : Phase == 2 ? BladeTwo : Phase == 3 ? ShadowCases : DawnCases) Play(Case);
		if (Phase != 4) continue;
		// How he looks with all, half and none of the light
		if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) for (const int32 Rays : {4, 2, 0})
		{
			Step(.1f, [=]() { if (ADuckCrowKing* King = FindKing(World)) { King->ForceRays(Rays); King->ForceAttack(int32(C::Clap)); } });
			Step(1.7f, [=]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (!King) return;
				const FVector Back = -King->GetActorForwardVector() * -560.;
				GetHero()->SetActorLocation(King->GetActorLocation() + Back - FVector(0., 0., 100.), false, nullptr, ETeleportType::TeleportPhysics);
				World->GetFirstPlayerController()->SetControlRotation((-Back).Rotation());
			});
			Step(.1f, [=]() { FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("fight-Rays-%d.png"), Rays), true, false); });
		}
		// Without a ray he begs for one. Blows break that off, and if nobody strikes him he gets it.
		TSharedRef<float> Weak = MakeShared<float>(0.f);
		for (const bool bStruck : {true, false})
		{
			Step(.1f, [=, this]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (!King) return;
				King->ForceRays(4);
				*Weak = King->Fervor(1.f);
				King->ForceRays(0);
				TestTrue(TEXT("Each lost ray makes him slower"), King->Fervor(1.f) > *Weak);
				TestTrue(TEXT("He begs"), King->ForceAttack(int32(C::Beg)));
			});
			Step(.8f, [=]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (King && bStruck) Hit(King, King->AttributeSet->GetMaxHealth() * .01f);
				if (bStruck && FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) FScreenshotRequest::RequestScreenshot(Output / TEXT("fight-Beg.png"), true, false);
			});
			if (bStruck) Step(.15f, [=, this]()
			{
				ADuckCrowKing* King = FindKing(World);
				if (King) TestTrue(TEXT("Blows break it off"), King->GetAttack() == 0 && King->GetRays() == 0 && King->GetBody()->GetPose() == uint8(ECrowPose::Tumble));
			});
			else Step(2.5f, [=, this]() { if (ADuckCrowKing* King = FindKing(World)) TestEqual(TEXT("Left alone he gets a ray back"), King->GetRays(), 1); });
		}
	}
	Step(.2f, [=, this]() { if (ADuckCrowKing* King = FindKing(World)) TestTrue(TEXT("Something to clean up"), King->ForceAttack(int32(C::Plant))); });
	Step(.5f, [=, this]()
	{
		ADuckCrowKing* King = FindKing(World);
		if (!King) return;
		TestTrue(TEXT("There are marks"), CountOf<ADuckFoxMark>(World) > 0);
		Hit(King, 1.e7f);
		TestTrue(TEXT("Now he dies"), King->IsDead());
	});
	Step(.3f, [=, this]()
	{
		TestEqual(TEXT("Nothing is left behind"), CountOf<ADuckFoxMark>(World) + CountOf<ADuckCrowRoad>(World) + CountOf<ADuckCrowSwarm>(World) + CountOf<ADuckCrowSpell>(World) + CountOf<ADuckCrowShade>(World) + CountOf<ADuckCrowSpark>(World) + CountOf<ADuckCrowDawn>(World) + CountOf<ADuckCrowSun>(World) + CountOf<ADuckCrowEcho>(World) + CountOf<ADuckHazardZone>(World), 0);
	});
	Step(3.2f, [=, this]() { TestEqual(TEXT("His body is gone"), CountOf<ADuckCrowKing>(World), 0); });
	return true;
}
#endif
