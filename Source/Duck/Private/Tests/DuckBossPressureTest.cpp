#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckDuelBoss.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "Stage/DuckWorldBuilder.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckBossPressureTest, "Duck.BossPressure",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDuckBossPressureTest::RunTest(const FString& Parameters)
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
	if (!Mode || !State || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	Mode->StartSinglePlayerRun(0);
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode](){ Mode->ActivateBossPortal(); }, .5f));

	// Stage 1 (Sorrel): a hero who stands still beside her is hurt by several different attacks,
	// each announced on the HUD. Duck.FoxBoss covers every attack's hit and its miss.
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this, Tells = TSet<FString>(), Hurt = 0, Last = -1.f]() mutable
	{
		auto* Player = Cast<ADuckPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
		TActorIterator<ADuckBossCharacter> Boss(World);
		if (!Boss || !Player || !Player->GetDuckAttributeSet() || State->StagePhase != EDuckStagePhase::BossFight) return false;
		if (Last < 0.f) TestTrue(TEXT("Stage 1 spawns the fox"), Boss->Form == EDuckBossForm::NineTailedFox);
		const auto* Stats = Player->GetDuckAttributeSet();
		const float Life = Stats->GetHealth() + Stats->GetShield();
		if (Last >= 0.f && Life < Last - 1.f)
		{
			++Hurt;
			TestTrue(TEXT("Her attacks are announced"), State->BossGimmickPrompt.Contains(TEXT("PHASE")));
		}
		if (State->BossGimmickPrompt.Contains(TEXT("\u00b7"))) Tells.Add(State->BossGimmickPrompt);
		Player->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
		Last = Stats->GetHealth() + Stats->GetShield();
		return Hurt >= 4 && Tells.Num() >= 3;
	}, [this]()
	{
		AddError(TEXT("Timed out waiting for Sorrel to press a stationary hero"));
		return true;
	}, 40.f));

	// Stages 2-5 (Glacier Rook, Veil of the Eclipse, Caldera King, Malcor):
	// Verify each commander spawns with its expected form, executes a signature spell,
	// punishes a melee face-tanking player at 280 cm with real damage, and chains cleanly into its follow-up move.
	struct FStageBossSpec
	{
		int32 Stage;
		EDuckBossForm Form;
		const TCHAR* Name;
	};
	static constexpr FStageBossSpec RemainingBosses[] = {
		{ 2, EDuckBossForm::GlacierRook, TEXT("GlacierRook") },
		{ 3, EDuckBossForm::Eclipse,     TEXT("Eclipse") },
		{ 4, EDuckBossForm::Caldera,     TEXT("Caldera") },
		{ 5, EDuckBossForm::Malcor,      TEXT("Malcor") }
	};

	for (const FStageBossSpec& Spec : RemainingBosses)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=]()
		{
			for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) It->Destroy();
			for (TActorIterator<ADuckHazardZone> It(World); It; ++It) It->Destroy();
			for (TActorIterator<ADuckProjectile> It(World); It; ++It) It->Destroy();
			if (auto* Player = Cast<ADuckPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
			{
				if (Player->IsDead())
				{
					Player->ReviveAtLocation(Player->GetActorLocation());
				}
				Player->GetCharacterMovement()->StopMovementImmediately();
				if (auto* ASC = Player->GetDuckASC())
				{
					if (const auto* Stats = Player->GetDuckAttributeSet())
					{
						ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
					}
				}
			}
			Mode->StartStage(Spec.Stage);
		}, 0.25f));

		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode]()
		{
			Mode->ActivateBossPortal();
		}, 0.35f));

		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this, bCheckedForm = false, bSeenOpeningSpell = false, Before = -1.f, bHurtBeside = false, bTold = true, Near = 0.f, Seen = TSet<int32>()]() mutable
		{
			if (State->StagePhase != EDuckStagePhase::BossFight) return false;
			auto* Player = Cast<ADuckPlayerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
			TActorIterator<ADuckBossCharacter> BossIt(World);
			if (!BossIt || !Player || !Player->GetDuckAttributeSet() || !Player->GetDuckASC()) return false;

			ADuckBossCharacter* Boss = *BossIt;
			if (Boss->IsDead()) return false;

			if (!bCheckedForm)
			{
				bCheckedForm = true;
				TestTrue(FString::Printf(TEXT("Stage %d spawns expected boss form (%s)"), Spec.Stage, Spec.Name), Boss->Form == Spec.Form);
			}

			// The jointed bosses have no common counter. Whoever stands still beside one must be hurt by an attack
			// of the first phase that was announced, and it must go on with another one.
			if (const auto* Duel = Cast<ADuckDuelBoss>(Boss))
			{
				auto* ASC = Player->GetDuckASC();
				const UDuckAttributeSet* Life = Player->GetDuckAttributeSet();
				if (Life->GetHealth() + Life->GetShield() < Life->GetMaxHealth() - 1.f) bHurtBeside |= Near > .5f;
				if (Player->IsDead()) Player->ReviveAtLocation(Player->GetActorLocation());
				ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Life->GetMaxHealth());
				const double Away = FVector::Dist2D(Player->GetActorLocation(), Boss->GetActorLocation());
				Near = Away < 1100. ? Near + World->GetDeltaSeconds() : 0.f;
				if (Duel->GetAttack())
				{
					Seen.Add(Duel->GetAttack());
					bTold &= State->BossGimmickPrompt.Contains(TEXT("·"));
				}
				if (!bHurtBeside || Seen.Num() < 2) return false;
				TestTrue(FString::Printf(TEXT("Stage %d (%s) announces its attacks"), Spec.Stage, Spec.Name), bTold);
				return true;
			}

			UDuckAbilitySystemComponent* PlayerASC = Player->GetDuckASC();
			const UDuckAttributeSet* Stats = Player->GetDuckAttributeSet();
			const FString& Tell = State->BossGimmickPrompt;

			if (!bSeenOpeningSpell && Tell.Contains(TEXT("—")) && !Tell.Contains(TEXT("SWEEP")) && !Tell.Contains(TEXT("RECOVERING")))
			{
				bSeenOpeningSpell = true;
			}

			auto PlaceAtMelee = [&]()
			{
				const FVector BossFeet = Boss->GetCharacterMovement()->GetActorFeetLocation();
				const FVector CapsuleOffset = Player->GetActorLocation() - Player->GetCharacterMovement()->GetActorFeetLocation();
				const ADuckWorldBuilder* WB = Mode->GetWorldBuilder();
				const FVector Center = WB ? WB->BossArenaCenter : BossFeet;
				FVector Dir = (Center - BossFeet).GetSafeNormal2D();
				if (Dir.IsNearlyZero()) Dir = FVector(1.f, 0.f, 0.f);

				FVector ChosenLoc = BossFeet + CapsuleOffset + Dir * 280.f + FVector(0.f, 0.f, 4.f);
				const FVector BossEye = BossFeet + FVector(0.f, 0.f, 90.f);
				for (int32 Try = 0; Try < 4; ++Try)
				{
					const FVector CandidateDir = Dir.RotateAngleAxis(90.f * Try, FVector::UpVector);
					const FVector CandidateLoc = BossFeet + CapsuleOffset + CandidateDir * 280.f + FVector(0.f, 0.f, 4.f);
					if (!World->LineTraceTestByObjectType(BossEye, CandidateLoc, FCollisionObjectQueryParams(ECC_WorldStatic)))
					{
						ChosenLoc = CandidateLoc;
						break;
					}
				}
				Player->GetCharacterMovement()->StopMovementImmediately();
				Player->SetActorLocation(ChosenLoc, false, nullptr, ETeleportType::TeleportPhysics);
			};

			if (Before < 0.f)
			{
				if (Player->IsDead())
				{
					Player->ReviveAtLocation(Boss->GetCharacterMovement()->GetActorFeetLocation());
				}
				// Clear stage-start invulnerability and keep HP full until the close-range counter starts.
				PlayerASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				PlayerASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());

				const FVector PlayerFeet = Player->GetCharacterMovement()->GetActorFeetLocation();
				const FVector BossFeet = Boss->GetCharacterMovement()->GetActorFeetLocation();
				if (Boss->GetCharacterMovement()->IsMovingOnGround() && FVector::Dist2D(PlayerFeet, BossFeet) > 330.f)
				{
					PlaceAtMelee();
				}

				if (!Tell.Contains(TEXT("SWEEP"))) return false;

				// Snap cleanly inside the sweep ring with clear LOS and snapshot life before the counter lands.
				PlaceAtMelee();
				PlayerASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				PlayerASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
				Before = Stats->GetHealth() + Stats->GetShield();
				return false;
			}

			if (Tell.Contains(TEXT("SWEEP"))) return false;

			const float AfterLife = Stats->GetHealth() + Stats->GetShield();
			TestTrue(FString::Printf(TEXT("Stage %d (%s) executed an opening spell"), Spec.Stage, Spec.Name), bSeenOpeningSpell);
			TestTrue(FString::Printf(TEXT("Stage %d (%s) close-range punish damages stationary player"), Spec.Stage, Spec.Name), AfterLife < Before);

			bool bValidFollowUp = false;
			switch (Spec.Form)
			{
			case EDuckBossForm::GlacierRook:
				bValidFollowUp = Tell.Contains(TEXT("RUSH")) || Tell.Contains(TEXT("SLAM")) || Tell.Contains(TEXT("PERMAFROST SPIKES"));
				break;
			case EDuckBossForm::Eclipse:
				bValidFollowUp = Tell.Contains(TEXT("ECLIPSE VOLLEY")) || Tell.Contains(TEXT("PRISM RAYS"));
				break;
			case EDuckBossForm::Caldera:
				bValidFollowUp = Tell.Contains(TEXT("QUAKE"));
				break;
			case EDuckBossForm::Malcor:
				bValidFollowUp = Tell.Contains(TEXT("RUSH")) || Tell.Contains(TEXT("SLAM")) || Tell.Contains(TEXT("FEATHER BARRAGE"));
				break;
			default:
				break;
			}
			TestTrue(FString::Printf(TEXT("Stage %d (%s) chained sweep into expected follow-up (tell: '%s')"), Spec.Stage, Spec.Name, *Tell), bValidFollowUp);
			return true;
		}, [this, Spec]()
		{
			AddError(FString::Printf(TEXT("Timed out waiting for Stage %d (%s) proximity counter and follow-up"), Spec.Stage, Spec.Name));
			return true;
		}, 24.f));
	}
	return true;
}
#endif
