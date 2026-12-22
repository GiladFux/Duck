#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckVfxShowcaseTest, "Duck.VfxShowcase",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FDuckVfxCase
	{
		const TCHAR* Name;
		EDuckHazardVisualStyle Style;
		FLinearColor Color;
		float Radius;
		float Telegraph;
		float Active;
		float CaptureDelay;
		bool bGravity = false;
		bool bHealer = false;
	};

	struct FDuckVfxShowcaseState
	{
		int32 Step = 0;
		int32 CaseIdx = 0;
		double ReadyAt = 0.0;
		double Timeout = FPlatformTime::Seconds() + 120.0;
		FString Directory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DuckQA/vfx-showcase")));
		FString LastShot;
		TWeakObjectPtr<ACameraActor> Cam;
		TWeakObjectPtr<ADuckHazardZone> ActiveZone;
		FVector ArenaOrigin = FVector::ZeroVector;
	};

	static const FDuckVfxCase ShowcaseCases[] = {
		{TEXT("01_GravitySingularity"), EDuckHazardVisualStyle::GravitySingularity, FLinearColor(0.55f, 0.22f, 1.0f, 1.f), 360.f, 0.08f, 3.8f, 0.65f, true, false},
		{TEXT("02_SporeCausticPool"),   EDuckHazardVisualStyle::SporeCausticPool,   FLinearColor(0.24f, 0.96f, 0.44f, 1.f), 340.f, 0.08f, 4.0f, 0.65f, false, true},
		{TEXT("03_SkyMeteorStrike"),    EDuckHazardVisualStyle::SkyStrike,          FLinearColor(1.0f, 0.56f, 0.14f, 1.f), 310.f, 1.20f, 0.0f, 0.98f, false, false},
		{TEXT("04_SkyLightningStrike"), EDuckHazardVisualStyle::SkyLightningStrike, FLinearColor(0.32f, 0.82f, 1.0f, 1.f), 300.f, 0.55f, 0.0f, 0.66f, false, false},
		{TEXT("05_GroundEarthSpikes"),  EDuckHazardVisualStyle::GroundSpike,        FLinearColor(1.0f, 0.42f, 0.10f, 1.f), 310.f, 0.50f, 0.0f, 0.62f, false, false},
		{TEXT("06_FrostCrystalField"),  EDuckHazardVisualStyle::FrostCrystalField,  FLinearColor(0.30f, 0.86f, 1.0f, 1.f), 320.f, 0.45f, 2.5f, 0.65f, false, false},
		{TEXT("07_VoidStarSeal"),       EDuckHazardVisualStyle::VoidStarSeal,       FLinearColor(0.76f, 0.28f, 1.0f, 1.f), 310.f, 1.10f, 0.0f, 0.72f, false, false},
		{TEXT("08_BlazingMagmaPool"),   EDuckHazardVisualStyle::BlazingMagmaPool,   FLinearColor(1.0f, 0.32f, 0.06f, 1.f), 330.f, 0.08f, 3.5f, 0.55f, false, false},
	};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckVfxShowcaseCommand, FAutomationTestBase*, Test, TSharedRef<FDuckVfxShowcaseState>, State);

bool FDuckVfxShowcaseCommand::Update()
{
	if (FPlatformTime::Seconds() > State->Timeout)
	{
		Test->AddError(TEXT("VfxShowcase timed out"));
		return true;
	}

	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() == NM_Standalone)
		{
			World = Context.World();
			break;
		}
	}
	if (!World || World->GetTimeSeconds() < State->ReadyAt || FScreenshotRequest::IsScreenshotRequested()) return false;

	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	auto* GM = World->GetAuthGameMode<ADuckGameMode>();
	auto* GS = World->GetGameState<ADuckGameState>();
	if (!PC || !GM || !GS) return false;

	if (!State->LastShot.IsEmpty())
	{
		Test->TestTrue(State->LastShot, IFileManager::Get().FileSize(*State->LastShot) > 0);
		State->LastShot.Reset();
	}

	if (State->Step == 0)
	{
		if (GS->StagePhase != EDuckStagePhase::MainMenu) return false;
		GM->StartSinglePlayerRun(2); // Solaris
		if (GM->ThreatDirector) GM->ThreatDirector->SetDirectorPaused(true);
		State->ReadyAt = World->GetTimeSeconds() + 1.0;
		State->Step = 1;
		return false;
	}

	if (State->Step == 1)
	{
		const ADuckWorldBuilder* WB = GM->GetWorldBuilder();
		const FVector Forward = WB ? WB->SpawnFacingRotation.Vector().GetSafeNormal2D() : FVector::ForwardVector;
		const FVector BaseCenter = (WB ? WB->StageSpawnCenter : FVector::ZeroVector) + Forward * 1250.f;
		const float GroundZ = WB ? WB->SampleGroundZ(FVector2D(BaseCenter.X, BaseCenter.Y), BaseCenter.Z) : BaseCenter.Z;
		State->ArenaOrigin = FVector(BaseCenter.X, BaseCenter.Y, GroundZ);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACameraActor* Cam = World->SpawnActor<ACameraActor>(State->ArenaOrigin - Forward * 760.f + FVector(0.f, 0.f, 540.f), FRotator::ZeroRotator, Params);
		if (Cam)
		{
			const FRotator LookRot = (State->ArenaOrigin + FVector(0.f, 0.f, 65.f) - Cam->GetActorLocation()).Rotation();
			Cam->SetActorRotation(LookRot);
			Cam->GetCameraComponent()->SetFieldOfView(60.f);
			PC->SetViewTarget(Cam);
			State->Cam = Cam;
		}
		if (APawn* Hero = PC->GetPawn())
		{
			Hero->SetActorLocation(State->ArenaOrigin - Forward * 1050.f + FVector(0.f, 0.f, 120.f));
		}
		State->Step = 2;
		State->ReadyAt = World->GetTimeSeconds() + 0.35;
		return false;
	}

	if (State->Step == 2)
	{
		if (State->ActiveZone.IsValid())
		{
			State->ActiveZone->Destroy();
			State->ActiveZone.Reset();
		}

		if (State->CaseIdx >= UE_ARRAY_COUNT(ShowcaseCases))
		{
			if (State->Cam.IsValid()) State->Cam->Destroy();
			return true;
		}

		const FDuckVfxCase& C = ShowcaseCases[State->CaseIdx];
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADuckHazardZone* Zone = World->SpawnActor<ADuckHazardZone>(State->ArenaOrigin, FRotator::ZeroRotator, Params);
		if (Test->TestNotNull(FString(TEXT("Spawned ")) + C.Name, Zone))
		{
			if (C.bGravity)
			{
				Zone->ConfigureGravityWell(PC->GetPawn(), C.Radius, C.Telegraph, C.Active, 0.f, 0.f, 950.f, 0.5f, C.Color);
			}
			else if (C.bHealer)
			{
				Zone->ConfigureHealingToxicPool(PC->GetPawn(), C.Radius, C.Telegraph, C.Active, 0.f, 0.f, 0.f, C.Color);
			}
			else
			{
				Zone->VisualStyle = C.Style;
				Zone->ConfigureHazard(PC->GetPawn(), C.Radius, C.Telegraph, C.Active, 0.f, false, false, C.Color,
					C.Style == EDuckHazardVisualStyle::FrostCrystalField ? DuckTags::Damage_Frost :
					C.Style == EDuckHazardVisualStyle::SkyLightningStrike ? DuckTags::Damage_Lightning :
					C.Style == EDuckHazardVisualStyle::VoidStarSeal ? DuckTags::Damage_Arcane : DuckTags::Damage_Fire);
				Zone->ConfigureBossStyle(C.Style, false, 0.f);
			}
			Test->TestTrue(FString(C.Name) + TEXT(" resolved prop mesh or custom shader"), Zone->TelegraphDisc && Zone->TelegraphDisc->GetMaterial(0) != nullptr);
			State->ActiveZone = Zone;
		}
		State->ReadyAt = World->GetTimeSeconds() + C.CaptureDelay;
		State->Step = 3;
		return false;
	}

	// Step 3: Capture screenshot
	const FDuckVfxCase& C = ShowcaseCases[State->CaseIdx];
	State->LastShot = FPaths::Combine(State->Directory, FString(C.Name) + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(State->LastShot, false, false);
	State->CaseIdx++;
	State->Step = 2;
	State->ReadyAt = World->GetTimeSeconds() + 0.35;
	return false;
}

bool FDuckVfxShowcaseTest::RunTest(const FString& Parameters)
{
	TSharedRef<FDuckVfxShowcaseState> State = MakeShared<FDuckVfxShowcaseState>();
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckVfxShowcaseCommand(this, State));
	return true;
}

#endif
