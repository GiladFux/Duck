#include "World/DuckReviveTotem.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckRivalDuck.h"
#include "EngineUtils.h"
#include "Items/DuckInventoryComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckReviveTotem::ADuckReviveTotem()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;	// Teammates get a marker to it from anywhere

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(200.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	TotemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TotemMesh"));
	TotemMesh->SetupAttachment(InteractSphere);
	TotemMesh->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	TotemMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.4f));

	BeaconMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeaconMesh"));
	BeaconMesh->SetupAttachment(InteractSphere);
	BeaconMesh->SetRelativeLocation(FVector(0.f, 0.f, 450.f));
	BeaconMesh->SetRelativeScale3D(FVector(0.14f, 0.14f, 9.0f));
	BeaconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeaconMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		TotemMesh->SetStaticMesh(CylMesh.Object);
		BeaconMesh->SetStaticMesh(CylMesh.Object);
	}
}

void ADuckReviveTotem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckReviveTotem, DownedPlayerName);
	DOREPLIFETIME(ADuckReviveTotem, ReviveGoldCost);
	DOREPLIFETIME(ADuckReviveTotem, bInBattle);
}

void ADuckReviveTotem::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
		const float Threat = GS ? FMath::Max(1.f, GS->ThreatLevel) : 1.f;
		ReviveGoldCost = DuckScaling::ComputeReviveCost(25, Threat);
		UpdateBattle(0.f);
	}

	// Swap primitive cylinder to imported Blender SM_ReviveTotem (preserving multi-material slots)
	if (UStaticMesh* CustomTotem = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_ReviveTotem.SM_ReviveTotem")))
	{
		bUsingCustomMesh = true;
		TotemMesh->SetStaticMesh(CustomTotem);
		TotemMesh->SetRelativeLocation(FVector::ZeroVector);
		TotemMesh->SetRelativeScale3D(FVector(0.95f));
	}

	UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (EmissiveMat)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(EmissiveMat, this))
		{
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.92f, 1.0f, 1.f));
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.35f, 3.0f, 3.8f, 1.f));
			MID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.8f);
			if (!bUsingCustomMesh && TotemMesh)
			{
				TotemMesh->SetMaterial(0, MID);
			}
			if (BeaconMesh)
			{
				BeaconMesh->SetMaterial(0, MID);
			}
		}
	}
}

void ADuckReviveTotem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	PulseTime += DeltaTime;
	if (HasAuthority()) UpdateBattle(DeltaTime);
	if (!bUsingCustomMesh && TotemMesh)
	{
		TotemMesh->AddLocalRotation(FRotator(0.f, 75.f * DeltaTime, 0.f));
	}
	if (BeaconMesh)
	{
		const float Width = BeaconWidth * (1.f + FMath::Sin(PulseTime * 3.8f) * 0.21f);
		BeaconMesh->SetRelativeScale3D(FVector(Width, Width, 9.0f));
	}
}

bool ADuckReviveTotem::IsBattleNear() const
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (GS && GS->StagePhase == EDuckStagePhase::BossFight) return true;
	// As far as an enemy follows before it gives up
	const double Reach = DuckScaling::Get().EnemyForgetDistance;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) > Reach) continue;
		// The rival only wants the chests until someone hits it
		if (const auto* Rival = Cast<ADuckRivalDuck>(*It))
		{
			if (Rival->WasHurt(6.f)) return true;
			continue;
		}
		const auto* Brain = Cast<ADuckEnemyAIController>(It->GetController());
		if (Brain && Brain->IsAlert()) return true;
	}
	return false;
}

void ADuckReviveTotem::UpdateBattle(float DeltaTime)
{
	CalmIn -= DeltaTime;
	LookIn -= DeltaTime;
	if (LookIn <= 0.f)
	{
		LookIn = .25f;
		if (IsBattleNear()) CalmIn = 3.f;
	}
	bInBattle = CalmIn > 0.f;
}

void ADuckReviveTotem::BindToDownedPlayer(ADuckPlayerCharacter* InPlayer)
{
	DownedPlayer = InPlayer;
	if (InPlayer && InPlayer->GetPlayerState())
	{
		DownedPlayerName = InPlayer->GetPlayerState()->GetPlayerName();
	}
	else
	{
		DownedPlayerName = TEXT("Teammate");
	}
}

bool ADuckReviveTotem::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	// Only the server knows who is bound here.
	if (HasAuthority() && (!DownedPlayer.IsValid() || !DownedPlayer->IsDead())) return false;
	return Interactor && !Interactor->IsDead() && Interactor != DownedPlayer.Get();
}

FText ADuckReviveTotem::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	const ADuckPlayerState* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	const UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	if (bInBattle) return FText::FromString(FString::Printf(TEXT("[E] Revive %s · Win the battle first"), *DownedPlayerName));
	// Interact charges nothing when the helper can't cover it, so a poor party is never stuck.
	if (Inv && Inv->Gold < ReviveGoldCost)
	{
		return FText::FromString(FString::Printf(TEXT("[E] Revive %s · Free (you have under %d Gold)"), *DownedPlayerName, ReviveGoldCost));
	}
	return FText::FromString(FString::Printf(TEXT("[E] Revive %s · %d Gold"), *DownedPlayerName, ReviveGoldCost));
}

void ADuckReviveTotem::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	// A second helper in the same frame must not pay for a teammate already on their feet.
	if (!HasAuthority() || IsActorBeingDestroyed() || !CanInteract_Implementation(Interactor) ||
		!DownedPlayer.IsValid() || !DownedPlayer->IsDead()) return;
	// Only between battles. Look again, someone may have just picked a fight.
	if (bInBattle || IsBattleNear()) return;

	if (ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>())
	{
		++PS->RunStats.Revives;
		if (PS->GetInventoryComponent() && PS->GetInventoryComponent()->Gold >= ReviveGoldCost)
		{
			PS->GetInventoryComponent()->SpendGold(ReviveGoldCost);
		}
	}

	DownedPlayer->ReviveAtLocation(GetActorLocation());
	Destroy();
}

// ---------------------------------------------------------------------------
// The totem of the stage

namespace DuckTotemArt
{
	const FLinearColor Glow(0.016f, 0.69f, 0.35f);
}

ADuckTotemPole::ADuckTotemPole()
{
	InteractSphere->SetSphereRadius(230.f);
	TotemMesh->SetRelativeLocation(FVector::ZeroVector);
	TotemMesh->SetRelativeScale3D(FVector::OneVector);
	BeaconMesh->SetRelativeLocation(FVector(0.f, 0.f, 760.f));
}

void ADuckTotemPole::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckTotemPole, bUsed);
}

void ADuckTotemPole::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) ReviveGoldCost = 0;
	bUsingCustomMesh = true;	// Never spins
	TotemMesh->SetRelativeScale3D(FVector::OneVector);
	if (auto* Pole = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_DuckTotemPole.SM_DuckTotemPole"))) TotemMesh->SetStaticMesh(Pole);
	if (auto* Light = Cast<UMaterialInstanceDynamic>(BeaconMesh->GetMaterial(0)))
	{
		Light->SetVectorParameterValue(TEXT("Color"), DuckTotemArt::Glow);
		Light->SetVectorParameterValue(TEXT("EmissiveColor"), DuckTotemArt::Glow * 3.f);
	}
	if (bUsed) ShowUsed();
}

void ADuckTotemPole::Tick(float DeltaTime)
{
	// A thin thread of light, and a beam to run to while someone needs it
	BeaconWidth = FMath::FInterpTo(BeaconWidth, GetFallen(GetWorld()).IsEmpty() ? 0.045f : 0.17f, DeltaTime, 3.f);
	Super::Tick(DeltaTime);
}

TArray<const ADuckPlayerState*> ADuckTotemPole::GetFallen(const UWorld* World)
{
	TArray<const ADuckPlayerState*> Fallen;
	const auto* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return Fallen;
	for (const APlayerState* Player : GS->PlayerArray)
	{
		const auto* Member = Cast<ADuckPlayerState>(Player);
		if (Member && Member->IsDowned() && !Member->IsChoosingChampion()) Fallen.Add(Member);
	}
	return Fallen;
}

bool ADuckTotemPole::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return !bUsed && Interactor && !Interactor->IsDead();
}

FText ADuckTotemPole::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	const TArray<const ADuckPlayerState*> Fallen = GetFallen(GetWorld());
	FString What = TEXT("Brings back the fallen, once");
	if (!Fallen.IsEmpty() && bInBattle) What = TEXT("Win the battle first");
	else if (Fallen.Num() == 1) What = TEXT("Bring back ") + Fallen[0]->GetPlayerName();
	else if (Fallen.Num() > 1) What = FString::Printf(TEXT("Bring back all %d"), Fallen.Num());
	return FText::FromString(TEXT("[E] Revive totem · ") + What);
}

void ADuckTotemPole::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || IsActorBeingDestroyed() || !CanInteract_Implementation(Interactor)) return;
	// Only between battles, the same as beside a fallen friend
	if (bInBattle || IsBattleNear()) return;

	TArray<ADuckPlayerCharacter*> Fallen;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It) if (It->IsDead()) Fallen.Add(*It);
	if (Fallen.IsEmpty()) return;	// Nothing is spent on nobody.

	// They stand up side by side in front of it.
	const FVector Base = GetActorLocation();
	const double Front = GetActorRotation().Yaw;
	for (int32 I = 0; I < Fallen.Num(); ++I)
	{
		const double Turn = (I % 2 ? 1. : -1.) * ((I + 1) / 2) * 55.;
		FVector Place = Base + FRotator(0., Front + Turn, 0.).Vector() * 215.;
		FHitResult Floor;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(DuckTotemFloor), false, this);
		if (GetWorld()->LineTraceSingleByObjectType(Floor, Place + FVector(0., 0., 220.), Place - FVector(0., 0., 260.), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) Place = Floor.ImpactPoint;
		Fallen[I]->ReviveAtLocation(Place);
	}
	if (auto* Helper = Interactor->GetPlayerState<ADuckPlayerState>()) Helper->RunStats.Revives += Fallen.Num();
	bUsed = true;
	OnRep_Used();
	ForceNetUpdate();
}

void ADuckTotemPole::OnRep_Used()
{
	if (!bUsed || !HasActorBegunPlay()) return;
	ShowUsed();
	if (GetNetMode() == NM_DedicatedServer) return;
	const FVector Base = GetActorLocation();
	ADuckVfxBurst::SpawnBurst(GetWorld(), Base + FVector(0., 0., 60.), DuckTotemArt::Glow * 2.f, 80.f, 620.f, 0.8f, EDuckVfxShape::ShockwaveRing);
	ADuckVfxBurst::SpawnBurst(GetWorld(), Base + FVector(0., 0., 60.), DuckTotemArt::Glow * 2.f, 60.f, 420.f, 0.9f, EDuckVfxShape::PillarBeam);
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime"), Base, 1.f, 0.8f);
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), Base, 0.8f, 0.7f);
}

void ADuckTotemPole::ShowUsed()
{
	BeaconMesh->SetVisibility(false);
	const int32 Slot = TotemMesh->GetMaterialIndex(TEXT("M_TotemGlow"));
	if (Slot == INDEX_NONE) return;
	if (auto* Dark = TotemMesh->CreateDynamicMaterialInstance(Slot))
	{
		Dark->SetScalarParameterValue(TEXT("EmissiveIntensity"), 0.f);
		for (const TCHAR* Tint : { TEXT("BaseColor"), TEXT("AccentColor") }) Dark->SetVectorParameterValue(Tint, FLinearColor(0.03f, 0.05f, 0.05f));
	}
}
