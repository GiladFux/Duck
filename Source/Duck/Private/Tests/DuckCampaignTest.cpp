#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPortal.h"
#include "CollisionShape.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Core/DuckPlayerState.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Stage/DuckHighlandPaths.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckCampaignTest, "Duck.Campaign",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckCampaignTest::RunTest(const FString& Parameters)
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
	if (!Mode || !State || !Mode->GetWorldBuilder() || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	const auto* Layout = Mode->GetWorldBuilder();
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);
	Mode->StartSinglePlayerRun(0);
	// Nobody plays this hero, and a death would end the run.
	if (auto* PS = World->GetFirstPlayerController()->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);

	auto QueueWaitForShot = [this](const FString& ShotPath)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([ShotPath]()
		{
			return IFileManager::Get().FileSize(*ShotPath) > 0;
		}, [this, ShotPath]()
		{
			AddError(TEXT("Missing campaign screenshot ") + ShotPath);
			return true;
		}, 10.f));
	};

	for (int32 Index = 1; Index <= DuckCampaign::Length; ++Index)
	{
		const FString RoadShot = Output / FString::Printf(TEXT("road-%d.png"), Index);
		const FString MidShot = Output / FString::Printf(TEXT("mid-%d.png"), Index);
		const FString ArenaShot = Output / FString::Printf(TEXT("arena-%d.png"), Index);

		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
		{
			static const TCHAR* Names[] = {TEXT("Highlands"), TEXT("Mire"), TEXT("Cliffs"), TEXT("Caldera"), TEXT("Spire")};
			TestEqual(TEXT("Stage progression"), State->StageIndex, Index);
			TestTrue(TEXT("Stage name"), State->ActiveThemeName.Contains(Names[Index - 1]));
			TestTrue(TEXT("Exploring"), State->StagePhase == EDuckStagePhase::Exploring);
			TestTrue(TEXT("Entry open"), Layout->StageBossPortal && Layout->StageBossPortal->bPortalActive);
			TestTrue(TEXT("Exit closed"), Layout->NextStagePortal && !Layout->NextStagePortal->bPortalActive);
			const auto Points = Layout->GetDistricts();
			const auto Links = Layout->GetSpans();
			// Smaller maps have fewer clearings, as in Duck.WildMap
			const double Breadth = Layout->GetRegion() ? Layout->GetRegion()->Breadth : 1.;
			TestTrue(TEXT("Region terrain loaded"), Points.Num() >= (Breadth < .85 || Layout->GetRegion()->Rock ? 6 : Breadth < 1. ? 9 : 11) && !Links.IsEmpty() && Layout->GetPlayableStageRadius() > 26000.f);
			// On a land of rock roads wind and lie on any floor. There every clearing has to be joined to the start by the ways of the enemies.
			const bool bRock = Layout->GetRegion() && Layout->GetRegion()->Rock;
			auto* Paths = bRock ? UDuckPathfinder::Get(World) : nullptr;
			for (int32 I = 0; Paths && I < Points.Num(); ++I)
			{
				if (!Layout->IsReachable(Points[I]) || !Paths->IsConnected(Points[I])) AddError(FString::Printf(TEXT("Stage %d clearing %d at %s is cut off"), Index, I, *Points[I].ToCompactString()));
			}
			for (auto Link : Links)
			{
				if (bRock) break;
				const FVector A = Points[Link.X], B = Points[Link.Y];
				const int32 Steps = FMath::CeilToInt(FVector::Dist2D(A, B) / 125.);
				double Previous = A.Z;
				for (int32 I = 0; I <= Steps; ++I)
				{
					const FVector2D XY(FMath::Lerp(A, B, double(I) / Steps));
					FVector Normal;
					const double Z = Layout->SampleGroundZWithNormal(XY, -1000.f, Normal);
					if (Z < ADuckWorldBuilder::MinLandZ || Normal.Z < .76 || FMath::Abs(Z - Previous) > 95.)
					{
						AddError(FString::Printf(TEXT("Stage %d broken crossing %d-%d at %s, Z %.0f to %.0f, normal %.2f"),
							Index, Link.X, Link.Y, *XY.ToString(), Previous, Z, Normal.Z));
						break;
					}
					Previous = Z;
				}
			}

			// Solid Scenery & Tree Collision Verification: query Chaos FPhysScene InstanceBodies[]
			// (ignoring other Layout components such as terrain hills) via chest-height (Z+90 cm) sweeps
			// to confirm every sampled tree trunk & solid biome prop blocks pawn movement BEFORE center.
			auto VerifySolidISM = [&](UInstancedStaticMeshComponent* ISM, const FString& Label) -> int32
			{
				if (!ISM || !ISM->GetStaticMesh() || ISM->GetInstanceCount() <= 0) return 0;
				TestTrue(Label + TEXT(" collision enabled"), ISM->IsCollisionEnabled() && ISM->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block);
				FCollisionQueryParams OnlyThisISM(SCENE_QUERY_STAT(DuckCampaignSolidISM), false);
				for (UActorComponent* Other : Layout->GetComponents())
				{
					if (const UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Other); Prim && Prim != ISM)
					{
						OnlyThisISM.AddIgnoredComponent(Prim);
					}
				}
				const FBox LocalBounds = ISM->GetStaticMesh()->GetBoundingBox();
				const bool bIsTree = (ISM == Layout->TreesISM || ISM == Layout->GoldenTreesISM);
				const int32 Total = ISM->GetInstanceCount();
				const int32 Samples = FMath::Min(8, Total);
				int32 BlockedCount = 0;
				for (int32 S = 0; S < Samples; ++S)
				{
					const int32 InstIdx = (S * Total) / Samples;
					FTransform Tx;
					if (!ISM->GetInstanceTransform(InstIdx, Tx, true)) continue;
					// Crags hang from cave ceilings as well as standing on the ground.
					// Sample 90 cm into the rock on the exposed side of its pivot.
					const bool bHanging = ISM->GetStaticMesh()->GetName() == TEXT("SM_CragPeak") && Tx.GetUnitAxis(EAxis::Z).Z < -.99;
					// The pivot of a chain link is its middle, not its foot.
					const bool bCentred = ISM->GetStaticMesh()->GetName() == TEXT("SM_ChainLink");
					FVector Target = Tx.GetLocation() + FVector(0., 0., bCentred ? 0. : bHanging ? -90. : 90.);
					// What fell lies beside its foot, and a low kerb has no chest: sample the middle of their body
					const FBox Body = LocalBounds.TransformBy(Tx);
					const bool bFallen = !bHanging && !bCentred && FMath::Abs(Tx.GetUnitAxis(EAxis::Z).Z) < .6;
					if (bFallen || (!bHanging && !bCentred && Body.Max.Z < Target.Z)) Target = Tx.TransformPosition(LocalBounds.GetCenter());
					const FVector ScaledSize = LocalBounds.GetSize() * Tx.GetScale3D().GetAbs();
					const float OuterR = bIsTree
						? FMath::Clamp(180.f * Tx.GetScale3D().GetAbsMax() + 120.f, 220.f, 440.f)
						: FMath::Clamp((bFallen ? float(ScaledSize.Size()) : float(FVector2D(ScaledSize.X, ScaledSize.Y).Size())) * 0.55f + 120.f, 240.f, bFallen || ScaledSize.Z > 1200. ? 2600.f : 900.f);	// from outside of the widest as well
					bool bBlockedBeforeCenter = false;
					for (int32 DirIdx = 0; DirIdx < 8; ++DirIdx)
					{
						const FVector Dir = FVector(1.f, 0.f, 0.f).RotateAngleAxis(DirIdx * 45.f, FVector::UpVector);
						const FVector TraceStart = Target + Dir * OuterR;
						// A neighbouring instance in the same cluster cannot satisfy this check.
						TArray<FHitResult> Hits;
						World->SweepMultiByObjectType(Hits, TraceStart, Target, FQuat::Identity,
							FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(20.f), OnlyThisISM);
						bBlockedBeforeCenter = Hits.ContainsByPredicate([&](const FHitResult& Hit)
						{
							return Hit.GetComponent() == ISM && Hit.Item == InstIdx && Hit.bBlockingHit &&
								!Hit.bStartPenetrating && Hit.Distance < OuterR - 4.f;
						});
						if (bBlockedBeforeCenter) break;
					}
					if (bBlockedBeforeCenter)
					{
						++BlockedCount;
					}
					else
					{
						AddError(FString::Printf(TEXT("Stage %d %s instance %d at %s failed chest-height solid collision sweep"),
							Index, *Label, InstIdx, *Tx.GetLocation().ToString()));
					}
				}
				return BlockedCount;
			};

			if (Index == 1)
			{
				TestTrue(TEXT("Stage 1 TreesISM populated"), Layout->TreesISM && Layout->TreesISM->GetInstanceCount() > 0);
				TestTrue(TEXT("Stage 1 GoldenTreesISM populated"), Layout->GoldenTreesISM && Layout->GoldenTreesISM->GetInstanceCount() > 0);
				VerifySolidISM(Layout->TreesISM.Get(), TEXT("Stage1 TreesISM"));
				VerifySolidISM(Layout->GoldenTreesISM.Get(), TEXT("Stage1 GoldenTreesISM"));
				VerifySolidISM(Layout->RocksISM.Get(), TEXT("Stage1 RocksISM"));
			}
			else if (Index == 2)
			{
				TestTrue(TEXT("Stage 2 TreesISM (SnowPine) populated"), Layout->TreesISM && Layout->TreesISM->GetInstanceCount() > 0);
				VerifySolidISM(Layout->TreesISM.Get(), TEXT("Stage2 TreesISM"));
			}

			if (Index >= 2)
			{
				int32 SolidBiomeISMsTested = 0;
				for (UActorComponent* Comp : Layout->GetComponents())
				{
					UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Comp);
					if (!ISM || !ISM->IsCollisionEnabled() || ISM->GetInstanceCount() <= 0 || !ISM->GetStaticMesh()) continue;
					if (ISM == Layout->TreesISM || ISM == Layout->GoldenTreesISM || ISM == Layout->RuinsArchISM) continue;
					const FString MeshName = ISM->GetStaticMesh()->GetName();
					// Archways intentionally have a clear walk-through center opening.
					if (MeshName.Contains(TEXT("Arch")) || MeshName.Contains(TEXT("Gate")) ||
						MeshName.Contains(TEXT("Chandelier")) || MeshName.Contains(TEXT("Halo")))
					{
						continue;
					}
					if (VerifySolidISM(ISM, FString::Printf(TEXT("Stage%d %s"), Index, *MeshName)) > 0)
					{
						++SolidBiomeISMsTested;
					}
				}
				TestTrue(FString::Printf(TEXT("Stage %d solid biome scenery verified"), Index), SolidBiomeISMsTested > 0);
			}

			const auto Pack = Mode->ThreatDirector->SpawnAmbushPack(Layout->StageSpawnCenter, 10.f);
			TestFalse(FString::Printf(TEXT("Stage %d ambush spawned"), Index), Pack.IsEmpty());
			if (!Points.IsEmpty())
			{
				const auto Spawn = Layout->StageSpawnCenter;
				TestTrue(FString::Printf(TEXT("Stage %d player on platform, ground %.0f, spawn %.0f"), Index, Points[0].Z, Spawn.Z),
					FMath::Abs(Spawn.Z - 115. - Points[0].Z) < 10.);
			}
			for (const auto& Enemy : Pack)
			{
				TestTrue(TEXT("Stage-specific guardian"), Enemy.IsValid() && Enemy->EncounterStage == Index &&
					DuckBalance::StageEnemies(Index).Contains(Enemy->EnemyId));
			}
			FScreenshotRequest::RequestScreenshot(RoadShot, true, false);
		}, 1.f));
		QueueWaitForShot(RoadShot);

		// Reposition pawn to a mid-route forward vantage point along the first crossing/road to capture mid-N.png.
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			APlayerController* PC = World->GetFirstPlayerController();
			if (!PC || !PC->GetPawn()) return true;
			FVector MidLoc = Layout->StageSpawnCenter;
			FRotator MidAim = Layout->SpawnFacingRotation;
			const auto Points = Layout->GetDistricts();
			const auto Links = Layout->GetSpans();
			if (!Points.IsEmpty() && !Links.IsEmpty())
			{
				const FVector A = Points[Links[0].X];
				const FVector B = Points[Links[0].Y];
				const FVector LerpPt = FMath::Lerp(A, B, 0.34);
				const float GZ = Layout->SampleGroundZ(FVector2D(LerpPt), LerpPt.Z);
				MidLoc = FVector(LerpPt.X, LerpPt.Y, GZ + 115.f);
				MidAim = (B - A).GetSafeNormal2D().Rotation();
				MidAim.Pitch = -8.f;
			}
			else
			{
				using namespace DuckStageLandmarks;
				const FJourney Journey = Journeys[Layout->StageLayoutSeed % UE_ARRAY_COUNT(Journeys)];
				const TArray<const FRoad*> Route = RouteToRift(Journey.Start, Journey.Rift);
				if (!Route.IsEmpty())
				{
					const FRoad* FirstRoad = Route[0];
					const bool bForward = (FirstRoad->A == Journey.Start);
					const double T = bForward ? 0.44 : 0.56;
					const FVector2D MidXY = FirstRoad->At(T);
					const FVector2D Dir = bForward ? FirstRoad->Direction(T) : -FirstRoad->Direction(T);
					const float GZ = Layout->SampleGroundZ(MidXY, 0.f);
					MidLoc = FVector(MidXY.X, MidXY.Y, GZ + 115.f);
					MidAim = FVector(Dir, 0.0).Rotation();
					MidAim.Pitch = -6.f;
				}
			}
			PC->GetPawn()->SetActorLocationAndRotation(MidLoc, FRotator(0.f, MidAim.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(MidAim);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([MidShot]()
		{
			FScreenshotRequest::RequestScreenshot(MidShot, true, false);
		}, 0.55f));
		QueueWaitForShot(MidShot);

		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode]() { Mode->ActivateBossPortal(); }, .25f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
		{
			static constexpr EDuckBossForm Expected[] = {EDuckBossForm::NineTailedFox, EDuckBossForm::GlacierRook,
				EDuckBossForm::Eclipse, EDuckBossForm::Caldera, EDuckBossForm::Malcor};
			TestTrue(TEXT("Fight started"), State->StagePhase == EDuckStagePhase::BossFight);
			int32 Commanders = 0;
			for (TActorIterator<ADuckBossCharacter> It(World); It; ++It)
			{
				++Commanders;
				TestTrue(TEXT("Correct commander"), It->Form == Expected[Index - 1]);
				TestTrue(TEXT("In boss arena"), Layout->IsNearBossArena(It->GetActorLocation()));
			}
			TestEqual(TEXT("One commander"), Commanders, 1);

			// Verify Stages 2-5 boss arenas use zero Engine BasicShapes (Cube/Cylinder/Cone) as cover!
			if (Index >= 2)
			{
				int32 SolidArenaCoverCount = 0;
				for (UActorComponent* Comp : Layout->GetComponents())
				{
					const UStaticMeshComponent* MeshComp = Cast<UStaticMeshComponent>(Comp);
					if (!MeshComp || !MeshComp->IsVisible() || MeshComp->bHiddenInGame || !MeshComp->IsCollisionEnabled()) continue;
					if (!Layout->IsNearBossArena(MeshComp->GetComponentLocation())) continue;
					const UStaticMesh* Mesh = MeshComp->GetStaticMesh();
					if (!Mesh) continue;
					const FString PkgName = Mesh->GetPackage()->GetName();
					const bool bIsBasicPrimitive =
						PkgName == TEXT("/Engine/BasicShapes/Cube") ||
						PkgName == TEXT("/Engine/BasicShapes/Cylinder") ||
						PkgName == TEXT("/Engine/BasicShapes/Cone");
					TestFalse(FString::Printf(TEXT("Stage %d boss cover %s must not use BasicShapes (%s)"),
						Index, *MeshComp->GetName(), *PkgName), bIsBasicPrimitive);
					if (MeshComp->GetName().StartsWith(TEXT("Court_")))
					{
						++SolidArenaCoverCount;
					}
				}
				TestTrue(FString::Printf(TEXT("Stage %d sculpted boss cover built"), Index), SolidArenaCoverCount > 0);
			}

			FScreenshotRequest::RequestScreenshot(ArenaShot, true, false);
		}, 3.2f));
		QueueWaitForShot(ArenaShot);

		// Simulate the kill notification, leaving damage and AI testing to combat tests.
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
		{
			for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) It->Destroy();
			Mode->OnBossDefeated(Layout->BossArenaCenter);
			TestTrue(TEXT("Exit open"), Layout->NextStagePortal && Layout->NextStagePortal->bPortalActive);
		}, .45f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
		{
			Mode->AdvanceToNextStage();
			TestTrue(TEXT("The rift leads to Duck Haven"), State->StagePhase == EDuckStagePhase::Haven && State->StageIndex == Index);
			TestFalse(TEXT("The arena rift closed"), Layout->NextStagePortal->bPortalActive);
		}, .45f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode]() { Mode->AdvanceToNextStage(); }, .45f));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
	{
		TestEqual(TEXT("Continued into stage six"), State->StageIndex, 6);
		TestTrue(TEXT("Back in Highlands"), State->ActiveThemeName.Contains(TEXT("Highlands")));
		TestTrue(TEXT("Threat retained"), State->ThreatLevel > FMath::Pow(DuckScaling::Get().StageThreatBase, 5.f));
	}, .65f));
	return true;
}
#endif
