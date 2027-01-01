#include "DuckGiantBout.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Boss/DuckGlacierRook.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckGlacierRookTest, "Duck.Boss.Rook",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDuckGlacierRookTest::RunTest(const FString& Parameters)
{
	using namespace DuckGiantBout;
	using A = EDuckRookAttack;
	UWorld* World = GiantArenaWorld(*this);
	if (!World) return false;
	Meet(*this, World, 2);
	auto Try = [this, World](const TCHAR* Name, A Attack, double Distance, TArray<float> Shots, bool bHurts = true)
	{
		for (const bool bAnswer : {false, true}) ADD_LATENT_AUTOMATION_COMMAND(FCaseCommand(this, World, {Name, int32(Attack), Distance, bAnswer, Shots, bHurts}));
	};

	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		auto* Rook = Cast<ADuckGlacierRook>(FindBoss(World));
		ADuckPlayerCharacter* Hero = FindHero(World);
		if (!TestNotNull(TEXT("Stage two is the rook"), Rook)) return;
		Put(*Rook, Middle(World));
		Rook->SetActorRotation(FRotator::ZeroRotator);
		Put(*Hero, Middle(World) + FVector(600., 0., 0.));
		TestEqual(TEXT("The shields hold in front"), Rook->GetDamageTakenScale(Hero, Hero), ADuckGlacierRook::FrontDamage, .001f);
		Put(*Hero, Middle(World) - FVector(600., 0., 0.));
		TestEqual(TEXT("And not behind"), Rook->GetDamageTakenScale(Hero, Hero), 1.f, .001f);
	}, .3f));
	Try(TEXT("Bash"), A::Bash, 420., {.5f, .76f, 1.5f});
	Try(TEXT("Slam"), A::Slam, 430., {.8f, 1.05f, 1.3f});
	Try(TEXT("Ramparts"), A::Ramparts, 900., {.65f, 1.15f}, false);
	Try(TEXT("Charge"), A::Charge, 1300., {.9f, 1.35f});
	Try(TEXT("Spit"), A::Spit, 1500., {.4f, .55f, 1.3f});
	Try(TEXT("Whirl"), A::Whirl, 380., {.55f, .78f});

	// Its own idea: a wall in its way breaks the armour.
	struct FLure { float Age = 0.f; float Before = 0.f; bool bStarted = false, bShot = false; };
	auto Lure = [this, World](A Attack, const TCHAR* Name)
	{
		TSharedRef<FLure> Run = MakeShared<FLure>();
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this]()
		{
			auto* Rook = Cast<ADuckGlacierRook>(FindBoss(World));
			ADuckPlayerCharacter* Hero = FindHero(World);
			if (!Rook || !Hero) return true;
			if (Run->Age == 0.f)
			{
				FPeek::Reset(*Rook, 1000.f);
				Put(*Rook, Middle(World) - FVector(900., 0., 0.));
				Rook->SetActorRotation(FRotator::ZeroRotator);
				Put(*Hero, Middle(World) + FVector(700., 0., 0.));
				ADuckBossBlock::Raise(*Rook, Middle(World) + FVector(260., 0., 0.), 0.f, .0f, 12.f);
			}
			Run->Age += World->GetDeltaSeconds();
			if (Run->Age < .5f) return false;
			if (!Run->bStarted)
			{
				Run->bStarted = true;
				Put(*Rook, Middle(World) - FVector(900., 0., 0.));
				Put(*Hero, Middle(World) + FVector(700., 0., 0.));
				// Starting over clears the walls, so this one comes back at once.
				TestTrue(FString(Name) + TEXT(" starts"), Rook->ForceAttack(int32(Attack)));
				ADuckBossBlock::Raise(*Rook, Middle(World) + FVector(260., 0., 0.), 0.f, -.05f, 12.f);
			}
			Heal(*Hero);
			if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots"))) Watch(World, Middle(World) + FVector(0., 0., 200.), Middle(World) + FVector(500., -1150., 380.));
			if (!Rook->IsBroken()) return false;
			if (!Run->bShot) { Run->bShot = true; Run->Before = Run->Age; }
			if (Run->Age < Run->Before + .7f) return false;
			Shoot(FString(Name) + TEXT("-Lured"));
			TestTrue(FString(Name) + TEXT(": open in front too"), Rook->GetDamageTakenScale(Hero, Hero) > 1.2f);
			TestTrue(FString(Name) + TEXT(": the hero behind the wall is unhurt"), Hero->GetActorLocation().X > Middle(World).X + 300.);
			return true;
		}, [this, Name]() { AddError(FString(Name) + TEXT(" never hit the wall")); return true; }, 6.f));
	};
	Lure(A::Charge, TEXT("Charge"));

	// A wall that comes up under a hero lets him out.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([World]()
	{
		ADuckDuelBoss* Rook = FindBoss(World);
		ADuckPlayerCharacter* Hero = FindHero(World);
		if (!Rook || !Hero) return;
		FPeek::Reset(*Rook, 1000.f);
		Put(*Hero, Middle(World) + FVector(700., 0., 0.));
		ADuckBossBlock::Raise(*Rook, Middle(World) + FVector(710., 40., 0.), 0.f, .1f, 12.f);
	}, .4f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		ADuckPlayerCharacter* Hero = FindHero(World);
		TActorIterator<ADuckBossBlock> Wall(World);
		if (!Hero || !TestTrue(TEXT("The wall stands"), Wall && Wall->IsStanding())) return;
		const FVector At = Wall->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation());
		TestTrue(TEXT("The hero is beside it and on the floor"), FMath::Abs(At.X) > ADuckBossBlock::HalfSize(EDuckBossBlock::IceWall).X + 30. && At.Z > 60. && At.Z < 130.);
	}, 1.3f));

	NextPhase(*this, World, 2, {.5f, .85f, 1.3f, 1.8f}, TEXT("Phase2"));
	Try(TEXT("Thrusts"), A::Thrusts, 620., {.6f, .74f, 2.2f});
	Try(TEXT("KnightMoves"), A::KnightMoves, 1000., {.4f, .72f, .95f});
	Try(TEXT("Joust"), A::Joust, 1300., {.8f, 1.05f});
	Try(TEXT("Spin"), A::Spin, 300., {.45f, .58f, 1.1f});
	Try(TEXT("Garden"), A::Garden, 900., {.6f, .8f, 2.f});
	Lure(A::Joust, TEXT("Joust"));

	NextPhase(*this, World, 3, {.6f, .95f, 1.3f}, TEXT("Phase3"));
	Try(TEXT("Figure"), A::Figure, 900., {.4f, 1.4f, 2.6f, 3.6f, 4.6f}, false);
	Try(TEXT("Slalom"), A::Slalom, 1000., {.5f, .85f, 1.5f});
	Try(TEXT("Pirouette"), A::Pirouette, 420., {.6f, .9f, 1.5f});
	Finish(*this, World, int32(A::Figure), 2.3f, {.4f, 1.f, 1.5f});
	return true;
}

#endif
