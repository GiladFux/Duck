#include "DuckGiantBout.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Boss/DuckCalderaKing.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckCalderaKingTest, "Duck.Boss.Caldera",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDuckCalderaKingTest::RunTest(const FString& Parameters)
{
	namespace Bout = DuckGiantBout;
	using A = EDuckKingAttack;
	UWorld* World = Bout::GiantArenaWorld(*this);
	if (!World) return false;
	Bout::Meet(*this, World, 4);
	auto Try = [this, World](const TCHAR* Name, A Attack, double Distance, TArray<float> Shots, bool bHurts = true)
	{
		for (const bool bAnswer : {false, true}) ADD_LATENT_AUTOMATION_COMMAND(Bout::FCaseCommand(this, World, {Name, int32(Attack), Distance, bAnswer, Shots, bHurts}));
	};
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		auto* King = Cast<ADuckCalderaKing>(Bout::FindBoss(World));
		if (!TestNotNull(TEXT("Stage four is the king"), King)) return;
		TestFalse(TEXT("His furnace is shut"), King->IsFurnaceOpen());
		TestEqual(TEXT("And he takes every blow as it is"), King->GetDamageTakenScale(nullptr, nullptr), 1.f, .001f);
	}, .3f));
	Try(TEXT("Fists"), A::Fists, 620., {.6f, .95f, 1.08f, 2.f, 3.2f});
	Try(TEXT("Hammer"), A::Hammer, 520., {1.05f, 1.32f, 1.6f, 2.9f});
	Try(TEXT("Clap"), A::Clap, 480., {.75f, .96f});
	Try(TEXT("Cracks"), A::Cracks, 1200., {.8f, 1.12f, 1.9f});
	Try(TEXT("Flop"), A::Flop, 1300., {.5f, 1.25f, 1.74f, 2.f});
	Try(TEXT("Sit"), A::Sit, -420., {.6f, .92f, 1.6f});

	Bout::NextPhase(*this, World, 2, {.4f, .7f, 1.1f, 1.7f}, TEXT("Phase2"));
	Try(TEXT("Boulders"), A::Boulders, 1300., {.25f, .8f, 1.1f, 1.7f, 2.4f});
	Try(TEXT("Furnace"), A::Furnace, 900., {1.3f, 1.95f, 2.8f, 4.1f});
	Try(TEXT("Embers"), A::Embers, 700., {.9f, 1.3f, 2.7f});
	Try(TEXT("Slide"), A::Slide, 1300., {.4f, 1.f, 1.45f, 1.9f});

	// His own boulders keep the fire off, and are good to stand on.
	struct FRock { float Age = 0.f; float Life = 0.f; int32 Shot = 0; bool bStarted = false; TWeakObjectPtr<ADuckBossBlock> Rock; };
	TSharedRef<FRock> Run = MakeShared<FRock>();
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this]()
	{
		auto* King = Cast<ADuckCalderaKing>(Bout::FindBoss(World));
		ADuckPlayerCharacter* Hero = Bout::FindHero(World);
		if (!King || !Hero) return true;
		Run->Age += World->GetDeltaSeconds();
		if (!Run->bStarted)
		{
			Run->bStarted = true;
			Bout::FPeek::Reset(*King, 1000.f);
			Bout::Put(*King, Bout::Middle(World) - FVector(600., 0., 0.));
			King->SetActorRotation(FRotator::ZeroRotator);
			Bout::Put(*Hero, Bout::Middle(World) + FVector(560., 0., 0.));
			TestTrue(TEXT("Furnace behind a boulder starts"), King->ForceAttack(int32(A::Furnace)));
			Run->Rock = ADuckBossBlock::Throw(*King, EDuckBossBlock::Boulder, Bout::Middle(World) + FVector(300., 0., 300.), Bout::Middle(World) + FVector(300., 0., 0.), .2f, 50.f, 20.f, nullptr);
			Bout::Heal(*Hero);
			Hero->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
			Run->Life = Hero->GetDuckAttributeSet()->GetHealth();
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots")))
		{
			Bout::Watch(World, Bout::Middle(World) + FVector(0., 0., 190.), Bout::Middle(World) + FVector(700., -1250., 420.));
			if (Run->Shot == 0 && Run->Age > 2.3f) { Run->Shot = 1; Bout::Shoot(TEXT("Furnace-Cover")); }
		}
		if (Run->Age < 3.2f) { if (Run->Age > 2.1f && Run->Age < 2.2f) TestTrue(TEXT("Open while he breathes"), King->IsFurnaceOpen() && King->GetDamageTakenScale(Hero, Hero) > 1.3f); return false; }
		TestTrue(TEXT("The boulder kept the fire off"), Hero->GetDuckAttributeSet()->GetHealth() >= Run->Life - .5f);
		if (Run->Age < 3.7f) return false;
		TestTrue(TEXT("And is burnt"), !Run->Rock.IsValid() || Run->Rock->IsBroken());
		return true;
	}, []() { return true; }, 8.f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([World]()
	{
		ADuckDuelBoss* King = Bout::FindBoss(World);
		ADuckPlayerCharacter* Hero = Bout::FindHero(World);
		if (!King || !Hero) return;
		Bout::FPeek::Reset(*King, 1000.f);
		Bout::Put(*King, Bout::Middle(World) - FVector(1200., 0., 0.));
		Bout::Put(*Hero, Bout::Middle(World) + FVector(900., 0., 0.));
		ADuckBossBlock::Throw(*King, EDuckBossBlock::Boulder, Bout::Middle(World) + FVector(900., 0., 400.), Bout::Middle(World) + FVector(920., 30., 0.), .15f, 50.f, 12.f, nullptr);
	}, .4f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		ADuckPlayerCharacter* Hero = Bout::FindHero(World);
		TActorIterator<ADuckBossBlock> Rock(World);
		while (Rock && Rock->IsBroken()) ++Rock;
		if (!Hero || !TestTrue(TEXT("The boulder stands"), Rock && Rock->IsStanding())) return;
		const FVector Half = ADuckBossBlock::HalfSize(EDuckBossBlock::Boulder), At = Rock->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation());
		TestTrue(TEXT("The hero is beside it or on it, and not in it"), FMath::Abs(At.X) > Half.X + 30. || FMath::Abs(At.Y) > Half.Y + 30. || At.Z > Half.Z * 2. + 80.);
		// High ground: the wave runs by below.
		Bout::Put(*Hero, Rock->GetActorLocation() + FVector(0., 0., Half.Z * 2.));
		Bout::Heal(*Hero);
		Hero->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
	}, 1.3f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		ADuckPlayerCharacter* Hero = Bout::FindHero(World);
		if (Hero) TestTrue(TEXT("A hero can stand on it"), Hero->GetCharacterMovement()->IsMovingOnGround() && Hero->GetCharacterMovement()->GetActorFeetLocation().Z > Bout::Middle(World).Z + 110.);
	}, .6f));

	Bout::NextPhase(*this, World, 3, {.5f, 1.f, 1.62f, 2.1f}, TEXT("Phase3"));
	Try(TEXT("Sweep"), A::Sweep, 600., {.85f, 1.1f, 1.95f, 2.2f});
	Try(TEXT("Club"), A::Club, 800., {.9f, 1.15f, 1.5f, 2.4f});
	Try(TEXT("Bat"), A::Bat, 1400., {.5f, .82f, .95f});
	Try(TEXT("Tantrum"), A::Tantrum, 700., {.5f, 1.15f, 1.5f, 5.6f});
	Bout::Finish(*this, World, int32(A::Tantrum), 1.3f, {.5f, 1.1f, 1.5f, 2.4f});
	return true;
}

#endif
