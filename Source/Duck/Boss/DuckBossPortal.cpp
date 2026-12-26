#include "Boss/DuckBossPortal.h"
#include "Core/DuckCampaign.h"
#include "Boss/DuckBossCharacter.h"
#include "Core/DuckGameState.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerState.h"
#include "Haven/DuckHavenComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Net/UnrealNetwork.h"

namespace DuckRiftArt
{
	/** Height of the ring's middle and of its top. Tools/blender/build_rift.py uses the same numbers. */
	constexpr float Middle = 330.f;
	constexpr float Top = 645.f;
	/** Glow, light and motes of the boss rift end here. It is found by exploring, not from across the map. */
	constexpr float GlowRange = 4500.f;
	constexpr float LightIntensity = 2600.f;

	struct FLook
	{
		const TCHAR* Name;
		/** The rift to the boss: the light of the stage itself */
		FLinearColor Boss, BossAccent;
		/** Every way onwards is some green, so it is never mistaken for the way to a boss. */
		FLinearColor Way, WayAccent;
	};
	const FLook& GetLook(EDuckRiftLook Look)
	{
		static const FLook Looks[] = {
			{TEXT("Highlands"), {1.35f, .50f, .045f}, {1.4f, .95f, .32f}, {.10f, .66f, .10f}, {.80f, .95f, .24f}},
			{TEXT("Mire"), {.035f, .36f, 1.f}, {.62f, .92f, 1.f}, {.02f, .72f, .42f}, {.66f, 1.f, .80f}},
			{TEXT("Cliffs"), {.27f, .31f, 1.f}, {.90f, .95f, 1.1f}, {.03f, .70f, .50f}, {.70f, 1.f, .90f}},
			{TEXT("Caldera"), {1.25f, .14f, .010f}, {1.4f, .74f, .10f}, {.03f, .74f, .30f}, {.72f, 1.f, .40f}},
			{TEXT("Spire"), {.90f, .012f, .045f}, {1.f, .55f, .10f}, {.02f, .66f, .28f}, {.95f, .86f, .32f}},
			{TEXT("Haven"), {.10f, .70f, .62f}, {1.f, .90f, .45f}, {.04f, .74f, .50f}, {1.f, .92f, .46f}},
		};
		return Looks[FMath::Min<int32>(static_cast<int32>(Look), UE_ARRAY_COUNT(Looks) - 1)];
	}
}

ADuckBossPortal::ADuckBossPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(260.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	Gate = CreateDefaultSubobject<USceneComponent>(TEXT("Gate"));
	Gate->SetupAttachment(InteractSphere);

	auto AddPart = [this](const TCHAR* Name, const FVector& Spot, float DrawDistance)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Gate);
		Part->SetRelativeLocation(Spot);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(false);
		Part->SetCullDistance(DrawDistance);
		return Part;
	};
	const FVector Middle(0.f, 0.f, DuckRiftArt::Middle);
	GateMesh = AddPart(TEXT("GateMesh"), FVector::ZeroVector, 0.f);
	GateMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GateMesh->SetCollisionResponseToAllChannels(ECR_Block);
	GateMesh->SetCastShadow(true);
	DressMesh = AddPart(TEXT("DressMesh"), FVector::ZeroVector, 0.f);
	DressMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	DressMesh->SetCollisionResponseToAllChannels(ECR_Block);
	DressMesh->SetCastShadow(true);
	ShardsMesh = AddPart(TEXT("ShardsMesh"), FVector::ZeroVector, 14000.f);
	ShardsMesh->SetCastShadow(true);
	ShardsMesh->SetBoundsScale(1.25f);
	ShardsMesh->SetWorldPositionOffsetDisableDistance(5000);
	OuterRing = AddPart(TEXT("OuterRing"), Middle + FVector(30.f, 0.f, 0.f), 9000.f);
	InnerRing = AddPart(TEXT("InnerRing"), Middle + FVector(40.f, 0.f, 0.f), 9000.f);
	SurfaceMesh = AddPart(TEXT("SurfaceMesh"), FVector::ZeroVector, 0.f);
	CoronaFront = AddPart(TEXT("CoronaFront"), FVector::ZeroVector, DuckRiftArt::GlowRange);
	CoronaBack = AddPart(TEXT("CoronaBack"), FVector::ZeroVector, DuckRiftArt::GlowRange);
	CoronaBack->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	BeamMesh = AddPart(TEXT("BeamMesh"), Middle, 0.f);

	RiftLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RiftLight"));
	RiftLight->SetupAttachment(Gate);
	RiftLight->SetRelativeLocation(Middle + FVector(120.f, 0.f, -60.f));
	RiftLight->SetMobility(EComponentMobility::Movable);
	RiftLight->SetCastShadows(false);
	RiftLight->SetAttenuationRadius(950.f);
	RiftLight->SetSourceRadius(120.f);
	RiftLight->SetIntensity(0.f);
	RiftLight->SetVisibility(false);
	RiftLight->MaxDrawDistance = DuckRiftArt::GlowRange;
	RiftLight->MaxDistanceFadeRange = 900.f;

	AmbientVfxComp = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AmbientVfxComp"));
	AmbientVfxComp->SetupAttachment(Gate);
	AmbientVfxComp->SetRelativeLocation(Middle);
	AmbientVfxComp->SetCullDistance(DuckRiftArt::GlowRange * 0.8f);
	AmbientVfxComp->bAutoActivate = false;
}

void ADuckBossPortal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckBossPortal, PortalMode);
	DOREPLIFETIME(ADuckBossPortal, bPortalActive);
	DOREPLIFETIME(ADuckBossPortal, Look);
}

void ADuckBossPortal::BeginPlay()
{
	Super::BeginPlay();
	RefreshVisuals();
}

void ADuckBossPortal::SetPortalActive(bool bActive)
{
	bPortalActive = bActive;
	RefreshVisuals();
}

void ADuckBossPortal::SetChapter(int32 Chapter)
{
	Look = static_cast<EDuckRiftLook>(FMath::Clamp(Chapter, 1, DuckCampaign::Length) - 1);
	RefreshVisuals();
}

void ADuckBossPortal::OnRep_PortalState()
{
	RefreshVisuals();
}

FVector ADuckBossPortal::GetRiftCenter() const
{
	return GetActorLocation() + FVector(0.f, 0.f, DuckRiftArt::Middle * GetScale());
}

FVector ADuckBossPortal::GetRiftTop() const
{
	return GetActorLocation() + FVector(0.f, 0.f, DuckRiftArt::Top * GetScale());
}

bool ADuckBossPortal::IsInSight(const FVector& Eye, const AActor* Viewer) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DuckRiftSight), false, this);
	if (Viewer) Params.AddIgnoredActor(Viewer);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, GetRiftCenter(), ECC_Visibility, Params)
		|| !GetWorld()->LineTraceSingleByChannel(Hit, Eye, GetRiftTop(), ECC_Visibility, Params);
}

void ADuckBossPortal::GetRiftColors(EDuckPortalMode Mode, EDuckRiftLook Look, FLinearColor& OutColor, FLinearColor& OutAccent)
{
	const DuckRiftArt::FLook& Art = DuckRiftArt::GetLook(Look);
	const bool bBoss = Mode == EDuckPortalMode::EnterBossArena;
	OutColor = bBoss ? Art.Boss : Art.Way;
	OutAccent = bBoss ? Art.BossAccent : Art.WayAccent;
}

void ADuckBossPortal::LoadArt()
{
	// The way out of the boss arena stays for the whole run and changes with the stage.
	const bool bLoop = PortalMode == EDuckPortalMode::LoopWithoutBoss;
	const int32 Wanted = static_cast<int32>(Look) * 2 + (bLoop ? 1 : 0);
	if (LoadedArt == Wanted) return;
	const bool bFirst = LoadedArt == INDEX_NONE;
	LoadedArt = Wanted;
	const FString Name = DuckRiftArt::GetLook(Look).Name;
	auto SetMesh = [](UStaticMeshComponent* Part, const FString& File)
	{
		auto* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), *File, *File));
		if (!Mesh) UE_LOG(LogTemp, Error, TEXT("Rift gate is missing %s"), *File);
		Part->SetStaticMesh(Mesh);
	};
	// A dedicated server only needs the solid parts.
	SetMesh(GateMesh, TEXT("SM_RiftGate_") + Name);
	SetMesh(DressMesh, TEXT("SM_RiftDress_") + (bLoop ? FString(TEXT("Loop")) : Name));
	if (GetNetMode() == NM_DedicatedServer) return;
	SetMesh(ShardsMesh, TEXT("SM_RiftShards_") + Name);
	if (bFirst)
	{
		SetMesh(OuterRing, TEXT("SM_RiftRingOuter"));
		SetMesh(InnerRing, TEXT("SM_RiftRingInner"));
		SetMesh(SurfaceMesh, TEXT("SM_RiftSurface"));
		SetMesh(CoronaFront, TEXT("SM_RiftCorona"));
		SetMesh(CoronaBack, TEXT("SM_RiftCorona"));
		SetMesh(BeamMesh, TEXT("SM_RiftBeam"));
		for (UStaticMeshComponent* Part : { SurfaceMesh.Get(), CoronaFront.Get(), BeamMesh.Get() })
		{
			if (UMaterialInterface* Material = Part->GetMaterial(0)) RiftMaterials.Add(Part->CreateDynamicMaterialInstance(0, Material));
		}
		if (CoronaFront->GetStaticMesh()) CoronaBack->SetMaterial(0, CoronaFront->GetMaterial(0));
		AmbientVfxComp->SetAsset(LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_PortalAmbient.NS_PortalAmbient")));
		// Two rifts side by side should not turn in step.
		SpinPhase = FMath::Frac(GetActorLocation().X * 0.0137f + GetActorLocation().Y * 0.0071f) * UE_TWO_PI;
	}
	// The turning rings are the same in every stage, but cut from the stone and metal of this gate.
	for (UStaticMeshComponent* Ring : { OuterRing.Get(), InnerRing.Get() })
	{
		for (const TCHAR* Kind : { TEXT("RiftStone"), TEXT("RiftGold") })
		{
			const int32 Slot = Ring->GetMaterialIndex(*FString::Printf(TEXT("M_%s"), Kind));
			const FString File = FString::Printf(TEXT("MI_%s_%s"), Kind, *Name);
			auto* Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Duck/Materials/Rift/%s.%s"), *File, *File));
			if (Slot != INDEX_NONE && Material) Ring->SetMaterial(Slot, Material);
		}
	}
}

void ADuckBossPortal::RefreshVisuals()
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay()) return;
	if (PortalMode == EDuckPortalMode::LeaveHaven) Look = EDuckRiftLook::Haven;
	LoadArt();
	Gate->SetRelativeScale3D(FVector(GetScale()));
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}

	FLinearColor Color, Accent;
	GetRiftColors(PortalMode, Look, Color, Accent);
	for (UMaterialInstanceDynamic* Material : RiftMaterials)
	{
		if (!Material) continue;
		Material->SetVectorParameterValue(TEXT("PortalColor"), Color);
		Material->SetVectorParameterValue(TEXT("AccentColor"), Accent);
		Material->SetScalarParameterValue(TEXT("HideFar"), IsHiddenRift() ? 1.f : 0.f);
	}
	RiftLight->SetLightColor(FLinearColor::LerpUsingHSV(Color, FLinearColor::White, 0.15f));
	if (bPortalActive) AmbientVfxComp->Activate();
	else AmbientVfxComp->Deactivate();

	SetActorTickInterval(0.f);
	SetActorTickEnabled(true);
	ApplyLook(0.f);
}

void ADuckBossPortal::ApplyLook(float Surge)
{
	FLinearColor Color, Accent;
	GetRiftColors(PortalMode, Look, Color, Accent);
	const bool bOpen = Open > 0.01f;
	const float Eased = FMath::InterpEaseInOut(0.f, 1.f, Open, 2.f);
	SurfaceMesh->SetVisibility(bOpen);
	CoronaFront->SetVisibility(bOpen);
	CoronaBack->SetVisibility(bOpen);
	BeamMesh->SetVisibility(bOpen && PortalMode == EDuckPortalMode::AdvanceNextStage);
	RiftLight->SetVisibility(bOpen);
	RiftLight->SetIntensity(DuckRiftArt::LightIntensity * Eased * (1.f + 0.07f * FMath::Sin(SpinPhase * 5.f) + 2.4f * Surge));
	for (UMaterialInstanceDynamic* Material : RiftMaterials)
	{
		if (!Material) continue;
		Material->SetScalarParameterValue(TEXT("Open"), Eased);
		Material->SetScalarParameterValue(TEXT("Activation"), Surge);
		Material->SetScalarParameterValue(TEXT("SpinPhase"), SpinPhase);
	}
	// Dormant runes keep a last trace of light.
	const float Power = FMath::Lerp(0.045f, PortalMode == EDuckPortalMode::LeaveHaven ? 2.f : 1.f, Eased);
	for (UStaticMeshComponent* Part : { GateMesh.Get(), DressMesh.Get(), ShardsMesh.Get(), OuterRing.Get(), InnerRing.Get() })
	{
		Part->SetCustomPrimitiveDataVector4(0, FVector4(Color.R, Color.G, Color.B, Power));
		Part->SetCustomPrimitiveDataFloat(4, Surge);
		Part->SetCustomPrimitiveDataFloat(5, IsHiddenRift() ? 1.f : 0.f);
	}
}

void ADuckBossPortal::MulticastPlayActivationSurge_Implementation()
{
	PlayActivationSurge();
}

void ADuckBossPortal::PlayActivationSurge()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	ActivationSurgeTimer = SurgeSeconds;
	SetActorTickInterval(0.f);
	SetActorTickEnabled(true);
	FLinearColor Color, Accent;
	GetRiftColors(PortalMode, Look, Color, Accent);
	ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"),
		GetActorLocation() + FVector(0.f, 0.f, 70.f * GetScale()), GetActorRotation(), FVector(1.45f * GetScale()), Color);
}

void ADuckBossPortal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ActivationSurgeTimer = FMath::Max(0.f, ActivationSurgeTimer - DeltaTime);
	// A hard flash that calms down slowly
	const float Age = SurgeSeconds - ActivationSurgeTimer;
	const float Surge = ActivationSurgeTimer > 0.f ? FMath::Min(1.f, Age / 0.18f) * FMath::Square(ActivationSurgeTimer / SurgeSeconds) : 0.f;

	// Even a rift that closes behind the party roars before it collapses.
	const bool bHoldOpen = bPortalActive || ActivationSurgeTimer > 0.9f;
	Open = FMath::FInterpConstantTo(Open, bHoldOpen ? 1.f : 0.f, DeltaTime, bHoldOpen ? 0.9f : 1.5f);

	const FVector* Eye = nullptr;
	FVector Spot;
	FRotator Turn;
	if (const auto* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->GetPlayerViewPoint(Spot, Turn);
		Eye = &Spot;
	}
	const bool bFar = Eye && FVector::DistSquared(*Eye, GetActorLocation()) > FMath::Square(12000.f);
	const float Step = FMath::Min(DeltaTime, 0.1f) * FMath::Max(Open, Surge);
	SpinPhase = FMath::Fmod(SpinPhase + Step * (0.06f + 4.2f * Surge), UE_TWO_PI * 1000.f);
	if (!bFar)
	{
		OuterRing->AddRelativeRotation(FRotator(0.f, 0.f, Step * (9.f + 260.f * Surge)));
		InnerRing->AddRelativeRotation(FRotator(0.f, 0.f, -Step * (15.f + 380.f * Surge)));
		const float Lift = 22.f * Surge;
		OuterRing->SetRelativeLocation(FVector(30.f + Lift, 0.f, DuckRiftArt::Middle));
		InnerRing->SetRelativeLocation(FVector(40.f + Lift * 2.f, 0.f, DuckRiftArt::Middle));
	}
	ApplyLook(Surge);

	const bool bChanging = ActivationSurgeTimer > 0.f || Open != (bPortalActive ? 1.f : 0.f);
	SetActorTickInterval(bChanging || !bFar ? 0.f : 0.5f);
	if (!bChanging && !bPortalActive) SetActorTickEnabled(false);
}

bool ADuckBossPortal::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	// One player opens the rift for the whole party. Nobody can restart its countdown.
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	return bPortalActive && Interactor && !Interactor->IsDead() && (!GS || GS->RiftDepartServerTime <= 0.f);
}

FText ADuckBossPortal::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	if (PortalMode == EDuckPortalMode::EnterBossArena)
	{
		const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
		return FText::FromString(FString::Printf(TEXT("[E] Challenge %s"),
			*ADuckBossCharacter::GetStageBossTitle(GS ? GS->StageIndex : 1)));
	}
	if (PortalMode == EDuckPortalMode::AdvanceNextStage) return FText::FromString(TEXT("[E] Enter Duck Haven"));
	if (PortalMode == EDuckPortalMode::LoopWithoutBoss) return FText::FromString(TEXT("[E] Skip Malcor and start the next loop"));

	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	const FString Next = GS && DuckCampaign::Stage(GS->StageIndex) == DuckCampaign::Length
		? FString(TEXT("Loop to Highlands")) : FString::Printf(TEXT("Go to stage %d"), GS ? GS->StageIndex + 1 : 1);
	int32 Ready = 0, Total = 0;
	UDuckHavenComponent::CountReady(GS, Ready, Total);
	const auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (Total <= 1) return FText::FromString(TEXT("[E] ") + Next);
	return FText::FromString(FString::Printf(TEXT("[E] %s \u00b7 %d/%d ready"),
		PS && PS->GetHaven()->bReady ? TEXT("Wait here longer") : *Next, Ready, Total));
}

void ADuckBossPortal::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;

	MulticastPlayActivationSurge();

	if (PortalMode == EDuckPortalMode::LeaveHaven)
	{
		// The game mode starts the next stage once everyone is ready.
		if (auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr)
		{
			PS->GetHaven()->bReady = !PS->GetHaven()->bReady;
		}
	}
	else if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->SetRiftOpener(Interactor);
		if (PortalMode == EDuckPortalMode::EnterBossArena)
		{
			GM->ActivateBossPortal();
		}
		else if (PortalMode == EDuckPortalMode::LoopWithoutBoss)
		{
			GM->LoopWithoutBoss();
		}
		else
		{
			GM->AdvanceToNextStage();
		}
	}
}
