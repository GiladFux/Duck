#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

namespace DuckTerrainQA
{
	int32 SeedFor(int32 Variant, int32 Skip);
}

/**
 * A look at every place of a map, from above and from the eyes of a player.
 *   -DuckChapter=1..5 (1)  -DuckVariant=0..2 (0) or -DuckSeed=N  -DuckWild for an invented one  -DuckKind=Wood for one kind only
 * Writes over.png, and <place>-<kind>-air.png and -eye.png for each.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckPlacesTest, "Duck.Places",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckPlacesTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	FString Run, Kind;
	if (GIsEditor || !Mode || !Mode->GetWorldBuilder() || World->GetNetMode() != NM_Standalone || !FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run))
	{
		AddError(TEXT("Run in a fresh standalone arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	auto* Layout = const_cast<ADuckWorldBuilder*>(Mode->GetWorldBuilder());
	auto* PC = World->GetFirstPlayerController();
	int32 Chapter = 1, Variant = 0, Seed = 0;
	FParse::Value(FCommandLine::Get(), TEXT("DuckChapter="), Chapter);
	FParse::Value(FCommandLine::Get(), TEXT("DuckVariant="), Variant);
	FParse::Value(FCommandLine::Get(), TEXT("DuckKind="), Kind);
	if (!FParse::Value(FCommandLine::Get(), TEXT("DuckSeed="), Seed)) Seed = DuckTerrainQA::SeedFor(Variant, 0);
	const bool bWild = FParse::Param(FCommandLine::Get(), TEXT("DuckWild"));

	Mode->StartSinglePlayerRun(0);
	if (auto* PS = PC->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	if (Mode->ThreatDirector) Mode->ThreatDirector->SetDirectorPaused(true);
	Layout->GenerateCampaignLayout(Chapter, Seed, bWild);
	UDuckStageThemeComponent::ApplyAtmosphereVisuals(World, nullptr, false, Chapter);
	if (PC->GetPawn()) PC->GetPawn()->SetActorLocation(Layout->StageSpawnCenter, false, nullptr, ETeleportType::TeleportPhysics);
	if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
	const FDuckRegion* Land = Layout->GetRegion();
	if (!TestNotNull(TEXT("Land"), Land)) return false;

	ACameraActor* Camera = World->SpawnActor<ACameraActor>();
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	auto Shoot = [&](const FString& Name, const FVector& Eye, const FVector& At, float Settle)
	{
		const FString Shot = Output / Name + TEXT(".png");
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
		{
			Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(80.f);
			PC->SetViewTarget(Camera);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Shot]() { FScreenshotRequest::RequestScreenshot(Shot, false, false); }, Settle));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot]() { return IFileManager::Get().FileSize(*Shot) > 0; },
			[this, Shot]() { AddError(TEXT("Missing screenshot ") + Shot); return true; }, 10.f));
	};
	Shoot(TEXT("over"), FVector(-27000., -15000., 25000.), FVector(-2500., -1500., 0.), 2.f);
	static const TCHAR* Names[] = {TEXT("Open"), TEXT("Wood"), TEXT("Stone"), TEXT("Ruin"), TEXT("Hollow")};
	for (int32 I = 0; I < Land->Places.Num(); ++I)
	{
		const FDuckRegion::FPlace& Place = Land->Places[I];
		const FString Name = Names[int32(Place.Kind)];
		if (!Kind.IsEmpty() && Kind != Name) continue;
		const FVector Middle(Place.At, Layout->SampleGroundZ(Place.At, 0.f));
		const FVector2D Side = FVector2D(1., 0.).GetRotated(Place.Axis + 35.);
		const FString Tag = FString::Printf(TEXT("%02d-%s"), I, *Name);
		Shoot(Tag + TEXT("-air"), Middle - FVector(Side * 3900., -3300.), Middle, .7f);
		// Where a player first sees it: from its edge
		FVector2D Edge = Place.At;
		double Inside;
		for (int32 Step = 0; Step < 30 && Land->PlaceAt(Edge - Side * 100., &Inside) == I && Inside > 450.; ++Step)
		{
			if (Land->IsReachable(Edge - Side * 100.)) Edge -= Side * 100.;
			else break;
		}
		const FVector Eye(Edge, Layout->SampleGroundZ(Edge, 0.f) + 300.);
		Shoot(Tag + TEXT("-eye"), Eye, Eye + FVector(Side, -.02) * 1000., .5f);
	}
	return true;
}
#endif
