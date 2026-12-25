#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckRelicComponent.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckBorerTest, "Duck.Borer",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

struct FDuckBorerRun
{
	TWeakObjectPtr<UWorld> Game;
	TWeakObjectPtr<ADuckEnemyCharacter> Enemy;
	FString Output;
	FDelegateHandle DamageHandle;
	double Next = 0.;
	int32 Step = 0;
	int32 Hits = 0;
	FVector Forward;
	FVector Entry;
	TArray<double> StoneHeights;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckBorerStep, FAutomationTestBase*, Test, TSharedRef<FDuckBorerRun>, Run);

bool FDuckBorerStep::Update()
{
	UWorld* Game = Run->Game.Get();
	if (!Test->TestNotNull(TEXT("Standalone world"), Game)) return true;
	const double Now = Game->GetTimeSeconds();
	if (Now < Run->Next) return false;
	auto* PC = Game->GetFirstPlayerController();
	auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	if (!Test->TestNotNull(TEXT("Embarked hero"), Hero)) return true;
	auto* Enemy = Run->Enemy.Get();
	if (Run->Step && !Test->TestNotNull(TEXT("Live Borer"), Enemy)) return true;
	auto* Rocks = Enemy ? Enemy->FindComponentByClass<UInstancedStaticMeshComponent>() : nullptr;
	if (Run->Step == 3 || Run->Step == 4)
	{
		if (!Test->TestNotNull(TEXT("Burrow trail"), Rocks) ||
			!Test->TestNotNull(TEXT("Trail mesh"), Rocks->GetStaticMesh().Get()) ||
			!Test->TestTrue(TEXT("Trail has stones"), Rocks->GetInstanceCount() > 0)) return true;
		if (Run->Step == 4 && !Test->TestEqual(TEXT("Same stones during travel"),
			Rocks->GetInstanceCount(), Run->StoneHeights.Num())) return true;
		bool bMoved = false;
		for (int32 I = 0; I < Rocks->GetInstanceCount(); ++I)
		{
			FTransform Stone;
			if (!Test->TestTrue(TEXT("Stone transform"), Rocks->GetInstanceTransform(I, Stone, true))) return true;
			const double Height = Stone.TransformPosition(Rocks->GetStaticMesh()->GetBounds().Origin).Z;
			if (Run->Step == 3) Run->StoneHeights.Add(Height);
			else if (FMath::Abs(Height - Run->StoneHeights[I]) > 20.) bMoved = true;
		}
		if (Run->Step == 4) Test->TestTrue(TEXT("Stones move vertically during travel"), bMoved);
	}
	auto Capture = [&](const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(Run->Output / Name, false, false);
	};
	auto View = [&](FVector Focus, FVector Eye)
	{
		if (auto* Camera = Game->SpawnActor<ACameraActor>(Eye, (Focus - Eye).Rotation()))
			PC->SetViewTarget(Camera);
	};

	switch (Run->Step++)
	{
	case 0:
	{
		UDuckEnemyData* Data = nullptr;
		for (auto* Candidate : UDuckContentRegistry::Get(Game)->GetAllEnemies())
			if (Candidate->BehaviorType == EDuckEnemyBehavior::RiftBorer) Data = Candidate;
		if (!Test->TestNotNull(TEXT("Registered Borer"), Data)) return true;
		PC->GetPlayerState<ADuckPlayerState>()->GetRelicComponent()->ClearRelics();
		Run->Forward = Hero->GetActorForwardVector().GetSafeNormal2D();
		const FVector Spawn = Hero->GetActorLocation() + Run->Forward * 740.f + FVector::UpVector * 65.f;
		Enemy = Game->SpawnActor<ADuckEnemyCharacter>(Spawn, (-Run->Forward).Rotation());
		if (!Test->TestNotNull(TEXT("Spawned Borer"), Enemy)) return true;
		Enemy->InitializeEnemy(Data, 1.f);
		if (auto* AI = Enemy->GetController()) AI->SetActorTickEnabled(false);
		Run->Enemy = Enemy;
		Run->DamageHandle = Hero->GetDuckAttributeSet()->OnDamageTaken.AddLambda(
			[State = Run](AActor* Source, float Damage, bool, FVector)
			{
				if (Source == State->Enemy.Get() && Damage > 0.f) ++State->Hits;
			});
		View(Spawn - FVector::UpVector * 80.f, Spawn - Run->Forward * 225.f + Hero->GetActorRightVector() * 105.f);
		Run->Next = Now + 1.;
		break;
	}
	case 1:
		Capture(TEXT("model.png"));
		Run->Next = Now + .25;
		break;
	case 2:
	{
		Run->Entry = Enemy->GetActorLocation();
		const FVector Focus = (Run->Entry + Hero->GetActorLocation()) * .5;
		View(Focus, Focus + Hero->GetActorRightVector() * 615.f + FVector::UpVector * 460.f);
		Enemy->PerformPrimaryEnemyAction(Hero, 0);
		Run->Next = Now + .92;
		break;
	}
	case 3:
		Test->TestTrue(TEXT("Burrowed during travel"), Enemy->IsBurrowed());
		Test->TestTrue(TEXT("Underground protection"), Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		Capture(TEXT("tunnel.png"));
		Run->Next = Now + .55;
		break;
	case 4:
		Test->TestEqual(TEXT("No premature hit"), Run->Hits, 0);
		Capture(TEXT("warning.png"));
		Run->Next = Now + .43;
		break;
	case 5:
		Capture(TEXT("emergence.png"));
		Test->TestTrue(TEXT("Trail cleared on emergence"), !Rocks || Rocks->GetInstanceCount() == 0);
		Test->TestTrue(TEXT("Surfaced in recovery"), !Enemy->IsBurrowed() && Enemy->IsAttackCommitted());
		Test->TestFalse(TEXT("Vulnerable again"), Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		Test->TestTrue(TEXT("Crossed opening"), FVector::Dist2D(Enemy->GetActorLocation(), Run->Entry) > 480.f);
		Test->TestEqual(TEXT("Standing target hit once"), Run->Hits, 1);
		Run->Next = Now + 1.25;
		break;
	case 6:
		Test->TestFalse(TEXT("Recovery ended"), Enemy->IsAttackCommitted());
		Enemy->PerformPrimaryEnemyAction(Hero, 0);
		Run->Next = Now + .8;
		break;
	case 7:
		Test->TestTrue(TEXT("Second warning locked"), Enemy->IsBurrowed());
		Test->TestTrue(TEXT("Move outside circle"), Hero->SetActorLocation(Run->Entry));
		// Looks before the ring of stones gets here. Duck.Enemies tests the ring.
		Run->Next = Now + 1.2;
		break;
	default:
		Test->TestTrue(TEXT("Second strike completed"), !Enemy->IsBurrowed() && Enemy->IsAttackCommitted());
		Test->TestEqual(TEXT("The eruption misses outside its circle"), Run->Hits, 1);
		Hero->GetDuckAttributeSet()->OnDamageTaken.Remove(Run->DamageHandle);
		for (const TCHAR* File : {TEXT("model.png"), TEXT("tunnel.png"), TEXT("warning.png"), TEXT("emergence.png")})
			Test->TestTrue(File, IFileManager::Get().FileSize(*(Run->Output / File)) > 0);
		return true;
	}
	return false;
}

bool FDuckBorerTest::RunTest(const FString& Parameters)
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* Game = Context.World();
		if (!Game || Context.WorldType != EWorldType::Game || Game->GetNetMode() != NM_Standalone) continue;
		auto* Mode = Game->GetAuthGameMode<ADuckGameMode>();
		if (!Mode || !Mode->ThreatDirector) continue;
		Mode->StartSinglePlayerRun(0);
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		auto Run = MakeShared<FDuckBorerRun>();
		Run->Game = Game;
		Run->Next = Game->GetTimeSeconds() + 4.;
		Run->Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA/borer"));
		IFileManager::Get().MakeDirectory(*Run->Output, true);
		ADD_LATENT_AUTOMATION_COMMAND(FDuckBorerStep(this, Run));
		return true;
	}
	AddError(TEXT("Run Duck.Borer in a standalone -game session"));
	return false;
}

#endif
