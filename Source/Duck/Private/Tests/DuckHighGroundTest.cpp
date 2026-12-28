#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "Engine/OverlapResult.h"
#include "World/DuckLootChest.h"
#include "World/DuckShop.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckHighGroundTest, "Duck.HighGround",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/**
 * What Docs/MAPS.md promises about high places, on all fifteen maps: most chests wait there and can be walked to, jump
 * pads throw a hero exactly where they should, and enemies follow up hills and over bridges.
 */
bool FDuckHighGroundTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	auto* State = World ? World->GetGameState<ADuckGameState>() : nullptr;
	auto* PC = World ? World->GetFirstPlayerController() : nullptr;
	auto* Paths = UDuckPathfinder::Get(World);
	if (GIsEditor || !Mode || !State || !PC || !Paths || World->GetNetMode() != NM_Standalone || State->StagePhase != EDuckStagePhase::MainMenu)
	{
		AddError(TEXT("Run in a fresh standalone arena game"));
		return false;
	}
	struct FHunter { TWeakObjectPtr<ADuckEnemyCharacter> Foe; double Walk = 0., Closest = MAX_dbl; bool bArrived = false; };
	struct FShared { TArray<FDuckJumpPad> Pads; TArray<FHunter> Hunters; FVector Perch; double Started = 0.; bool bUp = false; int32 Hitches = 0; };
	const TSharedRef<FShared> Data = MakeShared<FShared>();
	auto Hero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	auto PutHero = [=](const FVector& Feet)
	{
		Hero()->GetCharacterMovement()->StopMovementImmediately();
		Hero()->SetActorLocation(Feet + FVector(0., 0., 97.), false, nullptr, ETeleportType::TeleportPhysics);
	};
	auto Haste = [World](float Times) { World->GetWorldSettings()->SetTimeDilation(Times); };

	int32 OnlyChapter = 0;
	FParse::Value(FCommandLine::Get(), TEXT("DuckChapter="), OnlyChapter);
	Mode->StartSinglePlayerRun(0);
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		if (OnlyChapter && Chapter != OnlyChapter) continue;
		for (int32 Variant = 0; Variant < FDuckRegion::NumVariants; ++Variant)
		{
			const FString Tag = FString::Printf(TEXT("%d-%d"), Chapter, Variant);
			ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
			{
				Haste(1.f);
				int32 Seed = 6200 + Chapter * 10;
				while (FDuckRegion::VariantOf(Seed) != Variant) ++Seed;
				IConsoleVariable* Fixed = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.LayoutSeed"));
				if (Fixed) Fixed->Set(Seed);
				Mode->StartStage(Chapter);
				if (Fixed) Fixed->Set(0);
				Mode->ThreatDirector->SetDirectorPaused(true);
				Mode->ThreatDirector->ClearAllNonBossEnemies();
				Hero()->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
				const auto* Land = Mode->GetWorldBuilder();
				const FDuckRegion* Region = Land->GetRegion();
				if (!TestNotNull(Tag + TEXT(" land"), Region)) return;

				int32 Chests = 0, High = 0, Large = 0, LargeHigh = 0, Cut = 0;
				for (TActorIterator<ADuckLootChest> It(World); It; ++It)
				{
					if (It->IsHidden() || Land->IsNearBossArena(It->GetActorLocation())) continue;
					const FVector At = It->GetActorLocation();
					const bool bUp = Region->Perches.ContainsByPredicate([&](const FDuckRegion::FPerch& Perch) { return FVector::Dist(Perch.At, At) < 250.; });
					++Chests;
					High += bUp;
					Large += It->bGuaranteedRareOrBetter;
					LargeHigh += bUp && It->bGuaranteedRareOrBetter;
					if (Paths->IsConnected(At)) continue;
					++Cut;
					AddInfo(FString::Printf(TEXT("%s chest at %s cannot be walked to"), *Tag, *At.ToCompactString()));
				}
				int32 Shops = 0;
				for (TActorIterator<ADuckShop> It(World); It; ++It) Shops += !Land->IsNearBossArena(It->GetActorLocation());
				AddInfo(FString::Printf(TEXT("%s: %d of %d chests up high, %d of %d large ones, %d perches, %d pads, %d shops"), *Tag, High, Chests, LargeHigh, Large, Region->Perches.Num(), Region->Pads.Num(), Shops));
				int32 Lone = 0, Rough = 0, Grown = 0;
				for (const FDuckRegion::FPerch& Perch : Region->Perches)
				{
					if (!Paths->IsConnected(Perch.At))
					{
						++Lone;
						AddInfo(FString::Printf(TEXT("%s: cannot walk to %s, hill %d bridge %d (kind %d)"), *Tag, *Perch.At.ToCompactString(), Perch.Hill, Perch.Deck, Region->Decks.IsValidIndex(Perch.Deck) ? int32(Region->Decks[Perch.Deck].Kind) : -1));
					}
					Rough += !Land->IsSafeStandingSpot(Perch.At);
					Grown += !Land->IsClearOfFoliage(Perch.At, 140.f);
				}
				AddInfo(FString::Printf(TEXT("%s: perches cut off %d, too close to an edge %d, overgrown %d"), *Tag, Lone, Rough, Grown));
				TestEqual(Tag + TEXT(" perches out of reach"), Lone, 0);
				TestEqual(Tag + TEXT(" chests out of reach"), Cut, 0);
				TestTrue(Tag + TEXT(" chests up high"), High >= FMath::Min(.4 * Chests, .7 * Region->Perches.Num()));
				TestEqual(Tag + TEXT(" shops"), Shops, DuckBalance::RewardRules().ShopsPerStage);

				Data->Pads.Reset();
				const int32 Num = Region->Pads.Num();
				for (int32 I = 0; I < FMath::Min(Num, 3); ++I) Data->Pads.Add(Region->Pads[I * (Num - 1) / FMath::Max(1, FMath::Min(Num, 3) - 1)]);
			}, .2f));
			for (int32 I = 0; I < 3; ++I)
			{
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
				{
					Data->Started = World->GetTimeSeconds();
					Data->bUp = false;
					Data->Hitches = 0;
					Haste(3.f);
					if (Data->Pads.IsValidIndex(I)) PutHero(Data->Pads[I].From);
					return true;
				}));
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
				{
					if (!Data->Pads.IsValidIndex(I)) return true;
					const FDuckJumpPad& Pad = Data->Pads[I];
					if (World->GetDeltaSeconds() > .4 && Data->Hitches < 3)
					{
						// Seen for the first time a place may take that long to draw. Nobody flies an arc in one step, so off again.
						++Data->Hitches;
						Data->Started = World->GetTimeSeconds();
						Data->bUp = false;
						PutHero(Pad.From);
						return false;
					}
					const double Past = World->GetTimeSeconds() - Data->Started;
					const FVector Feet = Hero()->GetCharacterMovement()->GetActorFeetLocation();
					Data->bUp |= Feet.Z > Pad.From.Z + 250.;
					if (Past < 9. && !(Data->bUp && Hero()->GetCharacterMovement()->IsMovingOnGround())) return false;
					if (FVector::Dist2D(Feet, Pad.To) >= 160.)
					{
						const UPrimitiveComponent* Base = Hero()->GetMovementBase();
						AddInfo(FString::Printf(TEXT("%s pad %d ends at %s on %s"), *Tag, I, *Feet.ToCompactString(), *GetNameSafe(Base)));
					}
					TestTrue(FString::Printf(TEXT("%s pad %d from %s to %s lands there (%.0f beside, %.0f above, %.1f s)"), *Tag, I, *Pad.From.ToCompactString(), *Pad.To.ToCompactString(),
						FVector::Dist2D(Feet, Pad.To), Feet.Z - Pad.To.Z, Past), Data->bUp && FVector::Dist2D(Feet, Pad.To) < 160. && FMath::Abs(Feet.Z - Pad.To.Z) < 60.);
					return true;
				}));
			}
			if (Variant != Chapter % 3) continue;

			// Up here nobody is safe
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
			{
				const auto* Land = Mode->GetWorldBuilder();
				const FDuckRegion* Region = Land->GetRegion();
				Data->Hunters.Reset();
				const auto* Perch = Region->Perches.FindByPredicate([](const FDuckRegion::FPerch& P) { return P.Deck != INDEX_NONE; });
				if (!Perch) Perch = &Region->Perches[0];
				Data->Perch = Perch->At - FVector(FVector2D(Perch->At).GetSafeNormal() * 260., 0.);
				PutHero(Data->Perch);
				const auto* Field = Paths->FindField(Data->Perch);
				if (!TestNotNull(Tag + TEXT(" ways to the high place"), Field)) return true;
				FRandomStream Random(300 + Chapter);
				const TCHAR* Kinds[] = {TEXT("EmberJackal"), TEXT("RiftSwarmer"), TEXT("ObsidianCharger"), TEXT("StoneSentinel")};
				for (int32 Try = 0; Try < 8000 && Data->Hunters.Num() < UE_ARRAY_COUNT(Kinds); ++Try)
				{
					const double Turn = Random.FRandRange(0.f, 360.f);
					const double Away = Random.FRandRange(1500.f, 7000.f);
					const FVector2D XY = FVector2D(Data->Perch) + FVector2D(Away, 0.).GetRotated(Turn);
					const FVector Ground(XY, Land->SampleGroundZ(XY, -1000.f));
					if (!Land->IsReachable(XY) || !Land->IsSafeStandingSpot(Ground) || !Land->IsClearOfFoliage(Ground, 160.f)) continue;
					const double Walk = Paths->GetWalk(*Field, Ground);
					if (Walk < 2500. || Walk > 9500. || Data->Hunters.ContainsByPredicate([&](const FHunter& Other) { return FVector::Dist2D(Other.Foe->GetActorLocation(), Ground) < 700.; })) continue;
					UDuckEnemyData* Kind = nullptr;
					for (UDuckEnemyData* Each : UDuckContentRegistry::Get(World)->GetAllEnemies()) if (Each && Each->EnemyId == Kinds[Data->Hunters.Num()]) Kind = Each;
					if (!TestNotNull(TEXT("Enemy kind"), Kind)) return true;
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
					auto* Foe = World->SpawnActor<ADuckEnemyCharacter>(Ground + FVector(0., 0., 130.), FRotator::ZeroRotator, Params);
					Foe->InitializeEnemy(Kind, 1.f, EDuckEliteAffix::None, Chapter);
					FHunter& Hunter = Data->Hunters.AddDefaulted_GetRef();
					Hunter.Foe = Foe;
					Hunter.Walk = Walk;
				}
				TestTrue(FString::Printf(TEXT("%s hunters below (%d)"), *Tag, Data->Hunters.Num()), Data->Hunters.Num() >= 3);
				Data->Started = World->GetTimeSeconds();
				return true;
			}));
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
			{
				const FVector Here = Hero()->GetActorLocation();
				// The first ones up may shove the hero off. The others still have to come up here.
				if (FVector::Dist(Here, Data->Perch) > 600.) PutHero(Data->Perch);
				bool bAll = true;
				for (FHunter& Hunter : Data->Hunters)
				{
					if (const auto* Foe = Hunter.Foe.Get(); Foe && !Hunter.bArrived)
					{
						Hunter.Closest = FMath::Min(Hunter.Closest, FVector::Dist(Foe->GetActorLocation(), Here));
						// Some stop to charge or to shoot as soon as they are close enough for that
						Hunter.bArrived = Hunter.Closest < FMath::Max(700., double(Foe->GetAttackReach())) && FMath::Abs(Foe->GetActorLocation().Z - Here.Z) < 300.;
					}
					bAll &= Hunter.bArrived;
				}
				if (!bAll && World->GetTimeSeconds() - Data->Started < 45.) return false;
				const auto* Land = Mode->GetWorldBuilder();
				const FDuckRegion* Region = Land->GetRegion();
				for (const FHunter& Hunter : Data->Hunters)
				{
					const auto* Foe = Hunter.Foe.Get();
					if (Foe && !Hunter.bArrived)
					{
						// What stands in its way
						const FVector At = Foe->GetActorLocation();
						FString Beside;
						TArray<FOverlapResult> Found;
						FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckHighGround), false, Foe);
						World->OverlapMultiByChannel(Found, At, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(220.f), Query);
						for (const FOverlapResult& Each : Found) if (Each.GetComponent()) Beside += Each.GetComponent()->GetName() + (Each.bBlockingHit ? TEXT("! ") : TEXT(" "));
						double Along = 0., Side = 0.;
						for (const auto& Ravine : Region->Ravines) Beside += FString::Printf(TEXT("| ravine %.0f away at %.0f of %.0f, bridges %d "), Ravine.Distance(FVector2D(At), Along, Side), Along, Ravine.Length(), Ravine.Narrows.Num());
						AddInfo(FString::Printf(TEXT("%s: stuck at %s, ground %.0f, speed %.0f, beside %s"), *Tag, *At.ToCompactString(), Land->SampleGroundZ(FVector2D(At), -1.e4f), Foe->GetVelocity().Size(), *Beside));
					}
					TestTrue(FString::Printf(TEXT("%s: %s climbs %.0f to %s (closest %.0f, now %s)"), *Tag, Foe ? *Foe->EnemyData->EnemyId.ToString() : TEXT("a lost one"), Hunter.Walk,
						*Here.ToCompactString(), Hunter.Closest, Foe ? *Foe->GetActorLocation().ToCompactString() : TEXT("gone")), Hunter.bArrived);
				}
				AddInfo(FString::Printf(TEXT("%s: %d hunters up after %.1f s"), *Tag, Data->Hunters.Num(), World->GetTimeSeconds() - Data->Started));
				Mode->ThreatDirector->ClearAllNonBossEnemies();
				return true;
			}));
		}
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]() { Haste(1.f); return true; }));
	return true;
}
#endif
