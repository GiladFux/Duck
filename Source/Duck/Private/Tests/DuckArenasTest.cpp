#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Boss/DuckFoxMark.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "RHI.h"
#include "RenderTimer.h"
#include "StaticMeshResources.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

/**
 * The five boss arenas in every act: room for the fight, a way out of every corner, deadly ground where it looks deadly.
 * -DuckStage=1..5 for one stage only, -DuckShots for pictures and the cost of a frame.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckArenasTest, "Duck.Arenas",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace DuckArenaQA
{
	constexpr int32 Acts[] = {3, 3, 3, 3, 4};		// Of each stage, act 0 included
	constexpr double Settled = 3.4;					// The change of an act is over by then
	constexpr double Cell = 75., HeroRadius = 42., HeroHalf = 92., Jump = 95., Walkable = .616;
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);

	struct FSpot { double Z; bool bHome = false, bReached = false; };

	struct FGround
	{
		int32 Side = 0;
		TArray<TArray<FSpot, TInlineAllocator<2>>> Cells;
		FVector2D At(int32 I) const { return FVector2D(I % Side - Side / 2, I / Side - Side / 2) * Cell; }
	};

	FVector FloorOf(const ADuckWorldBuilder& Land) { return Land.BossArenaCenter - FVector(0., 0., 140.); }

	bool IsBlocked(const ADuckWorldBuilder& Land, const FVector& Feet, double Radius, double Half, double Lift, FString& What)
	{
		TArray<FOverlapResult> Hits;
		Land.GetWorld()->OverlapMultiByObjectType(Hits, FloorOf(Land) + Feet + FVector(0., 0., Half + Lift), FQuat::Identity, Solid, FCollisionShape::MakeCapsule(Radius, Half));
		for (const auto& Hit : Hits) if (Hit.GetActor() == &Land) { What = GetNameSafe(Hit.GetComponent()); return true; }
		return false;
	}

	/** Every place a hero can stand, and which of them lead to the middle and can be reached from there */
	FGround Explore(const ADuckWorldBuilder& Land)
	{
		UWorld* World = Land.GetWorld();
		const FVector Floor = FloorOf(Land);
		const FCollisionShape Body = FCollisionShape::MakeCapsule(HeroRadius - 2., HeroHalf - 2.);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckArenaQA));
		for (TActorIterator<APawn> It(World); It; ++It) Query.AddIgnoredActor(*It);
		FGround Out;
		Out.Side = 2 * FMath::FloorToInt32((ADuckWorldBuilder::BossFloorRadius - 120.) / Cell) + 1;
		Out.Cells.SetNum(Out.Side * Out.Side);
		for (int32 I = 0; I < Out.Cells.Num(); ++I)
		{
			if (Out.At(I).Size() > ADuckWorldBuilder::BossFloorRadius - 120.) continue;
			const FVector Foot = Floor + FVector(Out.At(I), 0.);
			for (const double Start : {75., 230., 420., 640., 900.})
			{
				const FVector From = Foot + FVector(0., 0., Start + HeroHalf);
				FHitResult Hit;
				if (World->OverlapAnyTestByObjectType(From, FQuat::Identity, Solid, Body, Query) ||
					!World->SweepSingleByObjectType(Hit, From, From - FVector(0., 0., Start + 400.), FQuat::Identity, Solid, Body, Query) || Hit.ImpactNormal.Z < Walkable) continue;
				const double Z = Hit.Location.Z - HeroHalf - Floor.Z;
				if (!Out.Cells[I].ContainsByPredicate([Z](const FSpot& Other) { return FMath::Abs(Other.Z - Z) < 25.; })) Out.Cells[I].Add({Z});
			}
		}
		// The inside of a boulder is no place: there is a roof when one looks down, and none when one looks up
		for (int32 I = 0; I < Out.Cells.Num(); ++I) Out.Cells[I].RemoveAll([&](const FSpot& Spot)
		{
			const FVector At = Floor + FVector(Out.At(I), Spot.Z + HeroHalf);
			const FCollisionQueryParams Fine(SCENE_QUERY_STAT(DuckArenaInside), true);
			FHitResult Down, Up;
			return World->LineTraceSingleByObjectType(Down, At + FVector(0., 0., 900.), At, Solid, Fine) && !World->LineTraceSingleByObjectType(Up, At, At + FVector(0., 0., 900.), Solid, Fine);
		});
		auto Spread = [&](bool bHome)
		{
			TArray<TPair<int32, int32>> Queue;
			const int32 Middle = Out.Cells.Num() / 2;
			auto Mark = [&](int32 C, int32 S) { FSpot& Spot = Out.Cells[C][S]; bool& bDone = bHome ? Spot.bHome : Spot.bReached; if (!bDone) { bDone = true; Queue.Emplace(C, S); } };
			for (int32 S = 0; S < Out.Cells[Middle].Num(); ++S) if (FMath::Abs(Out.Cells[Middle][S].Z) < 130.) Mark(Middle, S);
			for (int32 Next = 0; Next < Queue.Num(); ++Next)
			{
				const auto [C, S] = Queue[Next];
				const double Z = Out.Cells[C][S].Z;
				for (const int32 Step : {1, -1, Out.Side, -Out.Side, Out.Side + 1, Out.Side - 1, 1 - Out.Side, -1 - Out.Side})
				{
					const int32 N = C + Step;
					if (!Out.Cells.IsValidIndex(N) || FMath::Abs(N % Out.Side - C % Out.Side) > 1) continue;
					for (int32 T = 0; T < Out.Cells[N].Num(); ++T)
					{
						const double To = Out.Cells[N][T].Z;
						// Home is searched backwards: from there to here
						if ((bHome ? Z - To : To - Z) > Jump || (bHome ? Out.Cells[N][T].bHome : Out.Cells[N][T].bReached)) continue;
						const FVector Up(0., 0., FMath::Max(Z, To) + HeroHalf + 6.);
						if (!World->SweepTestByObjectType(Floor + FVector(Out.At(C), 0.) + Up, Floor + FVector(Out.At(N), 0.) + Up, FQuat::Identity, Solid, Body, Query)) Mark(N, T);
					}
				}
			}
		};
		Spread(true);
		Spread(false);
		return Out;
	}

	/** Patches of spots that fail, biggest first */
	TArray<TPair<int32, FVector>> Patches(const FGround& Ground, TFunctionRef<bool(const FSpot&, const FVector2D&)> Fails)
	{
		TArray<TPair<int32, FVector>> Out;
		TSet<int32> Seen;
		auto Find = [&](int32 C) -> const FSpot* { return Ground.Cells[C].FindByPredicate([&](const FSpot& S) { return Fails(S, Ground.At(C)); }); };
		for (int32 I = 0; I < Ground.Cells.Num(); ++I)
		{
			if (Seen.Contains(I) || !Find(I)) continue;
			TArray<int32> Queue = {I};
			Seen.Add(I);
			for (int32 Next = 0; Next < Queue.Num(); ++Next)
			{
				for (const int32 Step : {1, -1, Ground.Side, -Ground.Side})
				{
					const int32 N = Queue[Next] + Step;
					if (Ground.Cells.IsValidIndex(N) && !Seen.Contains(N) && Find(N)) { Seen.Add(N); Queue.Add(N); }
				}
			}
			Out.Emplace(Queue.Num(), FVector(Ground.At(I), Find(I)->Z));
		}
		Out.Sort([](const auto& A, const auto& B) { return A.Key > B.Key; });
		return Out;
	}

	struct FPiece { FTransform Pose; int32 Solid; };
	TMap<FString, FPiece> SolidPieces(const ADuckWorldBuilder& Land)
	{
		TMap<FString, FPiece> Out;
		TInlineComponentArray<UStaticMeshComponent*> Parts(&Land);
		for (const auto* Part : Parts)
			if (Land.IsNearBossArena(Part->GetComponentLocation())) Out.Add(Part->GetName(), {Part->GetComponentTransform(), int32(Part->GetCollisionEnabled())});
		return Out;
	}

	struct FArenaView { const TCHAR* Name; FVector Eye, At; float Fov; };
	const FArenaView Views[] = {
		{TEXT("entry"), {-2850., 0., 430.}, {1200., 0., 420.}, 85.f},
		{TEXT("above"), {-6200., -4300., 6400.}, {200., 100., 0.}, 62.f},
		{TEXT("hero"), {-620., -1750., 330.}, {900., 1900., 330.}, 90.f},
		{TEXT("back"), {2500., 900., 330.}, {-2500., -900., 450.}, 90.f},
	};
}

bool FDuckArenasTest::RunTest(const FString& Parameters)
{
	using namespace DuckArenaQA;
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	FString Run;
	if (GIsEditor || !Mode || !Mode->GetWorldBuilder() || World->GetNetMode() != NM_Standalone || !FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run))
	{
		AddError(TEXT("Run in a fresh standalone arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	auto* Land = const_cast<ADuckWorldBuilder*>(Mode->GetWorldBuilder());
	auto* State = World->GetGameState<ADuckGameState>();
	auto* PC = World->GetFirstPlayerController();
	const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("DuckShots"));
	int32 Only = 0;
	FParse::Value(FCommandLine::Get(), TEXT("DuckStage="), Only);
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);

	Mode->StartSinglePlayerRun(0);
	if (auto* PS = PC->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	if (Mode->ThreatDirector) Mode->ThreatDirector->SetDirectorPaused(true);
	if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
	const TSharedRef<TWeakObjectPtr<ACameraActor>> Camera = MakeShared<TWeakObjectPtr<ACameraActor>>();
	const TSharedRef<TWeakObjectPtr<AStaticMeshActor>> Dummy = MakeShared<TWeakObjectPtr<AStaticMeshActor>>();

	auto Step = [this](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto PutHero = [=](const FVector& Feet, float Yaw = 0.f)
	{
		auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		Hero->GetCharacterMovement()->StopMovementImmediately();
		Hero->SetActorLocationAndRotation(FloorOf(*Land) + Feet + FVector(0., 0., 96.), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	};

	Step(1.f, [=]()
	{
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		*Camera = World->SpawnActor<ACameraActor>();
		(*Camera)->GetCameraComponent()->SetConstraintAspectRatio(false);
		*Dummy = World->SpawnActor<AStaticMeshActor>();
		(*Dummy)->SetMobility(EComponentMobility::Movable);
		(*Dummy)->SetActorEnableCollision(false);
	});

	for (int32 Stage = 1; Stage <= 5; ++Stage)
	{
		if (Only && Stage != Only) continue;
		const TSharedRef<TMap<FString, FPiece>> Before = MakeShared<TMap<FString, FPiece>>();
		const TSharedRef<TArray<TMap<FString, FPiece>>> Played = MakeShared<TArray<TMap<FString, FPiece>>>();
		for (int32 Act = 0; Act < Acts[Stage - 1]; ++Act)
		{
			const FString Tag = FString::Printf(TEXT("arena-%d-act-%d"), Stage, Act);
			Step(.1f, [=]()
			{
				if (Act == 0)
				{
					State->StageIndex = Stage;
					State->StagePhase = EDuckStagePhase::BossFight;
					Land->GenerateCampaignLayout(Stage, 4711 + Stage);
					State->OnRep_StageLighting();
					static constexpr const TCHAR* Bodies[] = {TEXT("SM_BossDuck"), TEXT("SM_BossGlacierRook"), TEXT("SM_BossEclipse"), TEXT("SM_BossCaldera"), TEXT("SM_BossMalcor")};
					(*Dummy)->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), Bodies[Stage - 1], Bodies[Stage - 1])));
					(*Dummy)->SetActorLocationAndRotation(FloorOf(*Land) + FVector(900., 0., 0.), FRotator(0.f, 180.f, 0.f));
					(*Dummy)->SetActorScale3D(FVector(1.35));
				}
				else Land->SetArenaAct(Act);
				// In act 1 of the hall a hero stands where a chandelier comes down
				PutHero(Stage == 5 && Act == 1 ? FVector(1190., -2060., 0.) : FVector(-250., -160., 0.));
			});
			if (bShots && Act > 0) Step(.9f, [=]()
			{
				(*Camera)->SetActorLocationAndRotation(FloorOf(*Land) + Views[0].Eye, (Views[0].At - Views[0].Eye).Rotation());
				(*Camera)->GetCameraComponent()->SetFieldOfView(Views[0].Fov);
				PC->SetViewTarget(Camera->Get());
				FScreenshotRequest::RequestScreenshot(Output / Tag + TEXT("-change.png"), false, false);
			});
			Step(Act == 0 ? 2.f : Settled, [=, this]()
			{
				TestEqual(Tag, int32(Land->GetArenaAct()), Act);
				FString What;
				const FVector Stands = PC->GetPawn()->GetActorLocation() - FVector(0., 0., HeroHalf) - FloorOf(*Land);
				const bool bCaught = IsBlocked(*Land, Stands, HeroRadius - 3., HeroHalf - 3., 4., What);
				TestFalse(FString::Printf(TEXT("%s: the hero at %.0f %.0f is caught in %s"), *Tag, Stands.X, Stands.Y, *What), bCaught);
				TestTrue(FString::Printf(TEXT("%s: the hero stands on the ground (%.0f)"), *Tag, Stands.Z), FMath::Abs(Stands.Z) < 200.);
				const double Radius = Land->GetArenaRadius();
				TestTrue(FString::Printf(TEXT("%s is big enough (%.0f)"), *Tag, Radius), Radius >= 3000. && Radius <= ADuckWorldBuilder::BossFloorRadius);

				// Arrival, exit, boss and the places its helpers come from
				struct FPlace { const TCHAR* Name; FVector At; double R, H; };
				TArray<FPlace> Places = {{TEXT("boss"), {300., 0., 0.}, 260., 330.}, {TEXT("middle"), FVector::ZeroVector, 260., 330.}, {TEXT("exit"), {3600., 0., 0.}, 230., 200.}, {TEXT("way to the exit"), {3150., 0., 0.}, 120., 120.}};
				for (const double Y : {-360., -180., 0., 180., 360.}) Places.Add({TEXT("entry"), {-1950., Y, 0.}, 60., 100.});
				for (const double Yaw : {30., 150., 270.}) Places.Add({TEXT("helper"), FRotator(0., Yaw, 0.).Vector() * 2250., 130., 160.});
				for (const double Y : {-380., -190., 0., 190., 380.}) Places.Add({TEXT("party of the ending"), {2560., Y, 0.}, 60., 100.});
				for (const FPlace& P : Places)
				{
					TestFalse(FString::Printf(TEXT("%s: %s at %.0f %.0f is blocked by %s"), *Tag, P.Name, P.At.X, P.At.Y, *What), IsBlocked(*Land, P.At, P.R, P.H, 40., What));
					const double Z = Land->SampleGroundZ(FVector2D(FloorOf(*Land) + P.At), FloorOf(*Land).Z - 100.) - FloorOf(*Land).Z;
					TestTrue(FString::Printf(TEXT("%s: %s has level floor (%.0f)"), *Tag, P.Name, Z), FMath::Abs(Z) < 20.);
				}
				// A wide boss crosses the middle every way, and the whole length of the arena
				for (int32 I = 0; I < 8; ++I)
				{
					const FVector Way = FRotator(0., I * 22.5, 0.).Vector() * (I ? 1300. : 2600.);
					FHitResult Hit;
					World->SweepSingleByObjectType(Hit, FloorOf(*Land) - Way + FVector(0., 0., 375.), FloorOf(*Land) + Way + FVector(0., 0., 375.), FQuat::Identity, Solid, FCollisionShape::MakeCapsule(260., 330.));
					TestFalse(FString::Printf(TEXT("%s: %s stops a boss that crosses at %.0f degrees"), *Tag, *GetNameSafe(Hit.GetComponent()), I * 22.5), Hit.bBlockingHit);
				}

				// Nobody gets caught, and whatever looks like a step is one
				const FGround Ground = Explore(*Land);
				int32 Spots = 0, Deadly = 0;
				double Lowest = 0.;
				for (int32 I = 0; I < Ground.Cells.Num(); ++I) for (const FSpot& Spot : Ground.Cells[I])
				{
					++Spots;
					Lowest = FMath::Min(Lowest, Spot.Z);
					Deadly += Land->IsArenaDeadly(FloorOf(*Land) + FVector(Ground.At(I), Spot.Z));
				}
				const auto Trapped = Patches(Ground, [](const FSpot& S, const FVector2D&) { return !S.bHome; });
				for (int32 I = 0; I < FMath::Min(5, Trapped.Num()); ++I)
					AddError(FString::Printf(TEXT("%s: no way to the middle from %d spots around %.0f %.0f, height %.0f"), *Tag, Trapped[I].Key, Trapped[I].Value.X, Trapped[I].Value.Y, Trapped[I].Value.Z));
				const auto High = Patches(Ground, [](const FSpot& S, const FVector2D&) { return !S.bReached && S.Z > 20. && S.Z < 200.; });
				for (int32 I = 0; I < FMath::Min(5, High.Num()); ++I)
					if (High[I].Key >= 12) AddError(FString::Printf(TEXT("%s: %d spots around %.0f %.0f, height %.0f, cannot be climbed"), *Tag, High[I].Key, High[I].Value.X, High[I].Value.Y, High[I].Value.Z));
				AddInfo(FString::Printf(TEXT("ARENA %s: %d spots, %d deadly, lowest %.0f"), *Tag, Spots, Deadly, Lowest));
				TestTrue(Tag + TEXT(" has enough room"), (Spots - Deadly) * Cell * Cell > .55 * PI * Radius * Radius);
				TestTrue(Tag + TEXT(" is nowhere too deep"), Lowest > -130.);
				TestFalse(Tag + TEXT(" spares the middle"), Land->IsArenaDeadly(FloorOf(*Land)));
				if (Act == 0) TestEqual(Tag + TEXT(" starts harmless"), Deadly, 0);
				// The ground is deadly from the foot of the storm or below the lava that one sees, measured on its triangles, and nowhere without one
				double Foot = 0., LavaZ = -1e9;
				bool bHasLava = false;
				for (TActorIterator<AActor> It(World); It; ++It)
				{
					TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
					for (const UStaticMeshComponent* Mesh : Meshes)
					{
						if (!Mesh->GetStaticMesh() || !Mesh->IsVisible()) continue;
						const FString MeshName = Mesh->GetStaticMesh()->GetName();
						if (MeshName != TEXT("SM_Arena_StormRing") && MeshName != TEXT("SM_Arena_ForgeLava")) continue;
						const FPositionVertexBuffer& Points = Mesh->GetStaticMesh()->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
						for (uint32 I = 0; I < Points.GetNumVertices(); ++I)
						{
							const FVector At = Mesh->GetComponentTransform().TransformPosition(FVector(Points.VertexPosition(I))) - FloorOf(*Land);
							if (MeshName == TEXT("SM_Arena_StormRing"))
							{
								if (At.Z < 50.) Foot = FMath::Max(Foot, At.Size2D());
							}
							else
							{
								bHasLava = true;
								LavaZ = FMath::Max(LavaZ, At.Z);
							}
						}
					}
				}
				TestEqual(Tag + TEXT(": deadly ground and a hazard come together"), Deadly > 0, Foot > 0. || bHasLava);
				for (int32 Side = 0; Side < 16 && Foot > 0.; ++Side)
				{
					const FVector Way = FRotator(0., 22.5 * Side, 0.).Vector();
					TestFalse(Tag + TEXT(": safe in front of the storm"), Land->IsArenaDeadly(FloorOf(*Land) + Way * (Foot - 40.)));
					TestTrue(Tag + TEXT(": deadly behind the storm"), Land->IsArenaDeadly(FloorOf(*Land) + Way * (Foot + 40.)));
				}
				if (bHasLava)
				{
					const FVector ChannelXY = FRotator(0., 45., 0.).Vector() * 1500.;
					TestTrue(Tag + TEXT(": deadly below the lava"), Land->IsArenaDeadly(FloorOf(*Land) + ChannelXY + FVector(0., 0., LavaZ - 12.)));
					TestFalse(Tag + TEXT(": safe above the lava"), Land->IsArenaDeadly(FloorOf(*Land) + ChannelXY + FVector(0., 0., LavaZ + 12.)));
					TestFalse(Tag + TEXT(": safe at the center"), Land->IsArenaDeadly(FloorOf(*Land)));
				}

				if (Stage == 5) for (const FVector& Perch : Land->GetPerches())
				{
					const FVector Local = Perch - FloorOf(*Land);
					TestFalse(FString::Printf(TEXT("%s: perch at %.0f %.0f blocked by %s"), *Tag, Local.X, Local.Y, *What), IsBlocked(*Land, Local, 120., 190., 8., What));
					FHitResult Hit;
					TestTrue(FString::Printf(TEXT("%s: perch at %.0f %.0f stands on something"), *Tag, Local.X, Local.Y), World->LineTraceSingleByObjectType(Hit, Perch + FVector(0., 0., 30.), Perch - FVector(0., 0., 30.), Solid));
				}
				if (Act > 0) for (const auto& [Name, Piece] : SolidPieces(*Land))
				{
					const FPiece* Old = Before->Find(Name);
					if (Old && Piece.Solid && (!Old->Solid || !Old->Pose.Equals(Piece.Pose, 1.))) AddInfo(FString::Printf(TEXT("ARENA %s moves %s"), *Tag, *Name));
				}
				*Before = SolidPieces(*Land);
				Played->Add(*Before);
			});
			if (bShots) for (const FArenaView& View : Views)
			{
				const TSharedRef<TArray<double>> Gpu = MakeShared<TArray<double>>();
				Step(.05f, [=]()
				{
					(*Camera)->SetActorLocationAndRotation(FloorOf(*Land) + View.Eye, (View.At - View.Eye).Rotation());
					(*Camera)->GetCameraComponent()->SetFieldOfView(View.Fov);
					PC->SetViewTarget(Camera->Get());
					// Warnings have to stand out from every floor
					AActor* Hero = PC->GetPawn();
					if (auto* Circle = ADuckVfxBurst::SpawnBurst(World, FloorOf(*Land) + FVector(250., 850., 5.), FLinearColor(.46f, .16f, .92f), 380.f, 380.f, 3.f, EDuckVfxShape::GroundWarning)) Circle->SetOwner(Hero);
					ADuckFoxMark::Fan(*Hero, FloorOf(*Land) + FVector(-300., -900., 0.), FVector(1., -.4, 0.), 700.f, 45.f, 2.5f);
				});
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, Start = MakeShared<double>(0.)]()
				{
					const double Now = FPlatformTime::Seconds();
					if (*Start == 0.) *Start = Now;
					if (Now - *Start > .9) Gpu->Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
					return Now - *Start > 1.9;
				}));
				Step(.01f, [=, this]()
				{
					Gpu->Sort();
					if (Gpu->Num()) AddInfo(FString::Printf(TEXT("FRAME %s %s: gpu %.2f ms, calls %d, triangles %d k"), *Tag, View.Name, (*Gpu)[Gpu->Num() / 10], GNumDrawCallsRHI[0], GNumPrimitivesDrawnRHI[0] / 1000));
					FScreenshotRequest::RequestScreenshot(Output / Tag + TEXT("-") + View.Name + TEXT(".png"), false, false);
				});
				Step(.2f, []() {});
			}
		}
		// Whoever joins in the middle of an act has the same ground as the others
		Step(.1f, [=, this]()
		{
			for (int32 Act = 0; Act < Played->Num(); ++Act)
			{
				Land->GenerateCampaignLayout(Stage, 4711 + Stage);
				Land->SetArenaAct(Act);
				Land->ShowArenaAct(true);
				const auto Joined = SolidPieces(*Land);
				int32 Compared = 0;
				for (const auto& [Name, Piece] : (*Played)[Act])
				{
					// What nobody can touch has names of its own on every machine
					if (!Name.StartsWith(TEXT("Court_")) && !Piece.Solid) continue;
					const FPiece* Same = Joined.Find(Name);
					++Compared;
					TestTrue(FString::Printf(TEXT("Stage %d act %d: %s is the same for a late guest"), Stage, Act, *Name), Same && Same->Solid == Piece.Solid && Same->Pose.Equals(Piece.Pose, .5));
				}
				TestTrue(TEXT("There were pieces to compare"), Compared > 10);
			}
			Land->GenerateCampaignLayout(Stage, 4711 + Stage);
			TestEqual(FString::Printf(TEXT("Stage %d starts over in act 0"), Stage), int32(Land->GetArenaAct()), 0);
			State->OnRep_StageLighting();
		});
	}
	return true;
}
#endif
