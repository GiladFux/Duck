#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace
{
	struct FChestLook { const TCHAR* Mesh; const TCHAR* Name; FLinearColor Color; };

	const FChestLook& ChestLook(EDuckChestKind Kind)
	{
		static const FChestLook Looks[] = {
			{TEXT("LootChest"), TEXT("Relic Chest"), FLinearColor(1.f, 0.8f, 0.22f)},
			{TEXT("TwinChest"), TEXT("Twin Chest"), FLinearColor(0.25f, 1.f, 0.5f)},
			{TEXT("CursedChest"), TEXT("Cursed Chest"), FLinearColor(1.f, 0.08f, 0.06f)},
			{TEXT("GambleChest"), TEXT("Gambler's Chest"), FLinearColor(1.f, 0.3f, 0.75f)},
		};
		return Looks[static_cast<uint8>(Kind)];
	}

	constexpr float OpenLidPitch = 108.f;
	constexpr float SettleSeconds = 0.9f;
}

ADuckLootChest::ADuckLootChest()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(30000.f));	// In view across a wide valley

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(140.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	BaseMesh->SetupAttachment(InteractSphere);
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 35.f));
	BaseMesh->SetRelativeScale3D(FVector(1.05f, 0.72f, 0.62f));

	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(InteractSphere);
	LidHinge->SetRelativeLocation(FVector(-37.f, 0.f, 56.f));

	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(LidHinge);
	LidMesh->SetRelativeLocation(FVector(37.f, 0.f, 14.f));
	LidMesh->SetRelativeScale3D(FVector(1.10f, 0.76f, 0.22f));

	RarityBeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RarityBeamMesh"));
	RarityBeamMesh->SetupAttachment(InteractSphere);
	RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
	RarityBeamMesh->SetRelativeScale3D(FVector(0.14f, 0.14f, 2.2f));
	RarityBeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RarityBeamMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		BaseMesh->SetStaticMesh(CubeMesh.Object);
		LidMesh->SetStaticMesh(CubeMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		RarityBeamMesh->SetStaticMesh(CylMesh.Object);
	}
}

void ADuckLootChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckLootChest, BaseGoldCost);
	DOREPLIFETIME(ADuckLootChest, GoldCost);
	DOREPLIFETIME(ADuckLootChest, bGuaranteedRareOrBetter);
	DOREPLIFETIME_CONDITION(ADuckLootChest, bEquipmentChest, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckLootChest, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckLootChest, StackSeed, COND_InitialOnly);
	DOREPLIFETIME(ADuckLootChest, bIsOpened);
}

void ADuckLootChest::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		const FVector Location = GetActorLocation();
		StackSeed = HashCombine(GetTypeHash(FMath::RoundToInt(Location.X)), GetTypeHash(FMath::RoundToInt(Location.Y)));
		if (BaseGoldCost <= 0)
		{
			BaseGoldCost = bGuaranteedRareOrBetter ? 90 : 45;
		}
		RefreshScaledGoldCost();
	}

	const FChestLook& Look = ChestLook(Kind);
	TrimColor = bGuaranteedRareOrBetter
		? FLinearColor(0.86f, 0.36f, 1.0f, 1.f)
		: bEquipmentChest ? FLinearColor(0.03f, 0.95f, 1.f) : Look.Color;

	BaseMeshScale = bGuaranteedRareOrBetter ? 1.35f : 1.02f;

	// Prefer split hinged SM_LootChest_Base + SM_LootChest_Lid (fallback cleanly to SM_LootChest)
	auto LoadPart = [&](const TCHAR* Part)
	{
		const FString Name = FString::Printf(TEXT("SM_%s_%s"), bGuaranteedRareOrBetter ? TEXT("LargeChest") : bEquipmentChest ? TEXT("EquipmentChest") : Look.Mesh, Part);
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), *Name, *Name));
	};
	UStaticMesh* SplitBase = LoadPart(TEXT("Base"));
	UStaticMesh* SplitLid = LoadPart(TEXT("Lid"));

	if (SplitBase && SplitLid)
	{
		BaseMesh->SetStaticMesh(SplitBase);
		BaseMesh->SetRelativeLocation(FVector::ZeroVector);
		BaseMesh->SetRelativeScale3D(FVector(BaseMeshScale));

		if (LidHinge)
		{
			LidHinge->SetRelativeLocation(FVector(-37.f, 0.f, 56.f) * BaseMeshScale);
			LidHinge->SetRelativeRotation(FRotator::ZeroRotator);
		}
		if (LidMesh)
		{
			LidMesh->SetStaticMesh(SplitLid);
			LidMesh->SetRelativeLocation(FVector::ZeroVector);
			LidMesh->SetRelativeRotation(FRotator::ZeroRotator);
			LidMesh->SetRelativeScale3D(FVector(BaseMeshScale));
			LidMesh->SetVisibility(true);
			LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	else if (UStaticMesh* CustomChest = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_LootChest.SM_LootChest")))
	{
		BaseMesh->SetStaticMesh(CustomChest);
		BaseMesh->SetRelativeLocation(FVector::ZeroVector);
		BaseMesh->SetRelativeScale3D(FVector(BaseMeshScale));

		if (LidMesh)
		{
			LidMesh->SetVisibility(false);
			LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	else
	{
		UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!BaseMat)
		{
			BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		}
		if (BaseMat)
		{
			const FLinearColor ChestBase = bGuaranteedRareOrBetter ? FLinearColor(0.28f, 0.14f, 0.55f, 1.f) : FLinearColor(0.45f, 0.28f, 0.14f, 1.f);

			if (UMaterialInstanceDynamic* BaseMID = UMaterialInstanceDynamic::Create(BaseMat, this))
			{
				BaseMID->SetVectorParameterValue(TEXT("Color"), ChestBase);
				BaseMID->SetVectorParameterValue(TEXT("BaseColor"), ChestBase);
				BaseMesh->SetMaterial(0, BaseMID);
			}
			if (UMaterialInstanceDynamic* LidMID = UMaterialInstanceDynamic::Create(BaseMat, this))
			{
				LidMID->SetVectorParameterValue(TEXT("Color"), TrimColor);
				LidMID->SetVectorParameterValue(TEXT("BaseColor"), TrimColor);
				LidMID->SetVectorParameterValue(TEXT("EmissiveColor"), TrimColor * 1.4f);
				LidMesh->SetMaterial(0, LidMID);
			}
		}
	}

	// Emissive rarity glow beam / beacon above the chest
	if (RarityBeamMesh)
	{
		UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (EmissiveMat)
		{
			if (UMaterialInstanceDynamic* BeamMID = UMaterialInstanceDynamic::Create(EmissiveMat, this))
			{
				BeamMID->SetVectorParameterValue(TEXT("Color"), TrimColor * 2.5f);
				BeamMID->SetVectorParameterValue(TEXT("EmissiveColor"), TrimColor * (bGuaranteedRareOrBetter ? 4.5f : 2.8f));
				BeamMID->SetScalarParameterValue(TEXT("PulseSpeed"), bGuaranteedRareOrBetter ? 3.2f : 1.8f);
				RarityBeamMesh->SetMaterial(0, BeamMID);
			}
		}
		RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, bGuaranteedRareOrBetter ? 215.f : 135.f));
		RarityBeamMesh->SetRelativeScale3D(bGuaranteedRareOrBetter ? FVector(0.16f, 0.16f, 3.0f) : FVector(0.10f, 0.10f, 2.0f));
		RarityBeamMesh->SetVisibility(!bIsOpened);
	}

	BaseRest = BaseMesh->GetRelativeTransform();
	HingeRest = LidHinge->GetRelativeTransform();
	// Someone joining late receives old chests already open.
	if (bIsOpened) PoseLid(FRotator::ZeroRotator, 0.f, 0.f, OpenLidPitch);
}

void ADuckLootChest::OnRep_Opened()
{
	if (!bIsOpened || !HasActorBegunPlay() || GetNetMode() == NM_DedicatedServer) return;

	bAnimatingOpen = true;
	bBurst = false;
	OpenAnimElapsed = 0.f;

	OpenGlow = NewObject<UStaticMeshComponent>(this);
	OpenGlow->SetupAttachment(InteractSphere);
	OpenGlow->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	OpenGlow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OpenGlow->SetCastShadow(false);
	if (auto* Light = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")))
	{
		auto* MID = UMaterialInstanceDynamic::Create(Light, this);
		MID->SetVectorParameterValue(TEXT("Color"), TrimColor * 2.f);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), TrimColor * 2.f);
		OpenGlow->SetMaterial(0, MID);
	}
	OpenGlow->RegisterComponent();

	OpenLight = NewObject<UPointLightComponent>(this);
	OpenLight->SetupAttachment(InteractSphere);
	OpenLight->SetRelativeLocation(FVector(20.f, 0.f, 85.f) * BaseMeshScale);
	OpenLight->SetCastShadows(false);
	OpenLight->SetLightColor(TrimColor);
	OpenLight->SetAttenuationRadius(650.f * BaseMeshScale);
	OpenLight->SetIntensity(0.f);
	OpenLight->RegisterComponent();

	// The burst sits at GetBurstSeconds in both sounds.
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), bGuaranteedRareOrBetter
		? TEXT("/Game/Duck/Audio/SFX_LargeChestOpen.SFX_LargeChestOpen") : TEXT("/Game/Duck/Audio/SFX_ChestUnlock.SFX_ChestUnlock"),
		GetActorLocation() + FVector(0.f, 0.f, 60.f), 1.f, 1.f, 0.f);
	AnimateOpening();
}

void ADuckLootChest::PoseLid(const FRotator& Lean, float Hop, float Stretch, float LidPitch)
{
	const FVector Size(1.f - 0.5f * Stretch, 1.f - 0.5f * Stretch, 1.f + Stretch);
	const FVector Lift(0.f, 0.f, Hop);
	BaseMesh->SetRelativeLocationAndRotation(Lean.RotateVector(BaseRest.GetLocation() * Size) + Lift, Lean);
	BaseMesh->SetRelativeScale3D(BaseRest.GetScale3D() * Size);
	// Positive pitch lifts the front of the lid up and back around the hinge.
	LidHinge->SetRelativeLocationAndRotation(Lean.RotateVector(HingeRest.GetLocation() * Size) + Lift, Lean.Quaternion() * FRotator(LidPitch, 0.f, 0.f).Quaternion());
}

void ADuckLootChest::BurstOpen()
{
	bBurst = true;
	const FVector Mouth = GetActorLocation() + FVector(0.f, 0.f, 62.f * BaseMeshScale);
	const float Size = bGuaranteedRareOrBetter ? 1.6f : 1.f;
	ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"), Mouth, FRotator::ZeroRotator, FVector(1.1f * Size), TrimColor);
	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 15.f), TrimColor, 30.f, 230.f * Size, 0.45f, EDuckVfxShape::ShockwaveRing);
	ADuckVfxBurst::SpawnBurst(GetWorld(), Mouth, TrimColor, 15.f, 110.f * Size, 0.28f, EDuckVfxShape::SphereBurst);
	// The thin beam above the chest shoots up as a wide shaft of light.
	if (auto* Shaft = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield")))
	{
		auto* MID = UMaterialInstanceDynamic::Create(Shaft, this);
		MID->SetVectorParameterValue(TEXT("ShieldColor"), TrimColor);
		MID->SetVectorParameterValue(TEXT("Color"), TrimColor * 1.4f);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), TrimColor * 3.f);
		MID->SetScalarParameterValue(TEXT("RimPower"), 1.2f);
		RarityBeamMesh->SetMaterial(0, MID);
	}
}

void ADuckLootChest::AnimateOpening()
{
	const float Burst = GetBurstSeconds();
	const float Size = BaseMeshScale;
	const float BeamZ = 56.f * Size;
	const float BeamHeight = bGuaranteedRareOrBetter ? 3.f : 2.f;
	if (OpenAnimElapsed < Burst)
	{
		// Three jolts against the latches, each one stronger, while the light above is drawn into the chest.
		const float Way = OpenAnimElapsed / Burst;
		const int32 Jolt = FMath::Min(2, FMath::FloorToInt(Way * 3.f));
		const float Since = (Way * 3.f - Jolt) * Burst / 3.f;
		const float Kick = (0.45f + 0.275f * Jolt) * FMath::Exp(-Since * 9.f);
		const float Shake = FMath::Sin(OpenAnimElapsed * 58.f);
		PoseLid(FRotator(0.f, 2.4f * Kick * Shake, 3.4f * Kick * FMath::Cos(OpenAnimElapsed * 47.f)),
			9.f * Kick * FMath::Abs(FMath::Sin(Since * 22.f)), -0.09f * Way * Way,
			11.f * Kick * FMath::Abs(FMath::Cos(Since * 26.f)) + 5.f * Way * Way);
		const float Beam = FMath::Square(1.f - FMath::Min(1.f, Way * 1.25f));
		RarityBeamMesh->SetRelativeScale3D(FVector(0.1f * Size * (0.4f + 0.6f * Beam), 0.1f * Size * (0.4f + 0.6f * Beam), FMath::Max(0.01f, BeamHeight * Beam)));
		RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, BeamZ + 50.f * BeamHeight * Beam));
		OpenGlow->SetRelativeLocation(FVector(0.f, 0.f, 50.f * Size));
		OpenGlow->SetRelativeScale3D(FVector(0.58f, 0.8f, 0.1f) * Size);
		OpenLight->SetIntensity(7000.f * (Way * Way + 0.5f * Kick));
		return;
	}
	if (!bBurst) BurstOpen();
	const float Since = OpenAnimElapsed - Burst;
	const float Left = FMath::Max(0.f, 1.f - Since / SettleSeconds);
	// The lid flies past its rest, swings back and settles.
	const float Swing = FMath::Exp(-7.f * Since) * FMath::Cos(12.f * Since) * FMath::Min(1.f, Left * 5.f);
	const float Bounce = FMath::Exp(-6.5f * Since) * FMath::Min(1.f, Left * 5.f);
	PoseLid(FRotator(2.5f * Bounce * FMath::Sin(Since * 24.f), 0.f, 0.f), 16.f * Bounce * FMath::Abs(FMath::Sin(Since * 11.f)),
		0.2f * Bounce * FMath::Cos(Since * 19.f), OpenLidPitch - (OpenLidPitch - 5.f) * Swing);
	const float Rise = 1.f - FMath::Exp(-11.f * Since);
	const float Wide = 0.62f * Size * (0.35f + 0.65f * Rise);
	RarityBeamMesh->SetRelativeScale3D(FVector(Wide * 0.75f, Wide, (BeamHeight + 1.6f) * Rise + 0.01f));
	RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, BeamZ + 50.f * (BeamHeight + 1.6f) * Rise));
	if (auto* MID = Cast<UMaterialInstanceDynamic>(RarityBeamMesh->GetMaterial(0))) MID->SetScalarParameterValue(TEXT("OpacityScale"), 0.8f * Left * Left);
	// The glow sinks back to the bottom of the chest.
	OpenGlow->SetRelativeLocation(FVector(0.f, 0.f, FMath::Lerp(8.f, 50.f, Left) * Size));
	OpenGlow->SetRelativeScale3D(FVector(0.58f, 0.8f, 0.1f) * Size * FMath::Max(0.01f, Left));
	OpenLight->SetIntensity(20000.f * Left * Left);
	if (Left > 0.f) return;

	bAnimatingOpen = false;
	RarityBeamMesh->SetVisibility(false);
	OpenGlow->DestroyComponent();
	OpenLight->DestroyComponent();
	OpenGlow = nullptr;
	OpenLight = nullptr;
}

void ADuckLootChest::RefreshScaledGoldCost()
{
	if (!HasAuthority() || bIsOpened) return;
	const UWorld* World = GetWorld();
	const ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	const float Threat = GS ? FMath::Max(1.f, GS->ThreatLevel) : 1.f;
	const int32 Base = BaseGoldCost > 0 ? BaseGoldCost : (bGuaranteedRareOrBetter ? 90 : 45);
	GoldCost = DuckScaling::ComputeChestCost(Base, Threat);
	const auto& Rules = DuckBalance::RewardRules();
	if (Kind == EDuckChestKind::Cursed) GoldCost = 0;
	else if (Kind == EDuckChestKind::Twin) GoldCost = DuckScaling::RoundToGoldStep(GoldCost * Rules.TwinCostPercent / 100.f);
	else if (Kind == EDuckChestKind::Gamble) GoldCost = DuckScaling::RoundToGoldStep(GoldCost * Rules.GambleCostPercent / 100.f);
}

float ADuckLootChest::GetHealthCost(const ADuckPlayerCharacter* Interactor) const
{
	const auto* PS = Kind == EDuckChestKind::Cursed && Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	return PS ? FMath::RoundToFloat(PS->GetDuckAttributeSet()->GetMaxHealth() * DuckBalance::RewardRules().CursedHealthPercent / 100.f) : 0.f;
}

int32 ADuckLootChest::RollRelicCount() const
{
	if (Kind == EDuckChestKind::Twin) return 2;
	if (Kind != EDuckChestKind::Gamble) return 1;
	const auto& Rules = DuckBalance::RewardRules();
	const float Roll = FMath::FRand() * 100.f;
	return Roll < Rules.GambleEmptyPercent ? 0 : Roll < 100.f - Rules.GambleDoublePercent ? 1 : 2;
}

void ADuckLootChest::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (HasAuthority() && !bIsOpened)
	{
		CostRefreshTimer += DeltaTime;
		if (CostRefreshTimer >= 1.0f)
		{
			CostRefreshTimer = 0.f;
			if (const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr)
			{
				if (GS->StagePhase == EDuckStagePhase::Exploring)
				{
					RefreshScaledGoldCost();
				}
			}
		}
	}

	if (!bAnimatingOpen) return;

	OpenAnimElapsed += DeltaTime;
	AnimateOpening();
}

bool ADuckLootChest::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return !bIsOpened && Interactor && !Interactor->IsDead();
}

FString ADuckLootChest::GetPingName() const
{
	return bGuaranteedRareOrBetter ? TEXT("Large Chest") : bEquipmentChest ? TEXT("Equipment Chest") : ChestLook(Kind).Name;
}

FText ADuckLootChest::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	const TCHAR* Name = bGuaranteedRareOrBetter ? TEXT("Large Chest") : bEquipmentChest ? TEXT("Equipment Chest") : ChestLook(Kind).Name;
	switch (Kind)
	{
	case EDuckChestKind::Cursed:
	{
		const auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
		const float Cost = GetHealthCost(Interactor);
		const bool bEnough = PS && PS->GetDuckAttributeSet()->GetHealth() > Cost;
		return FText::FromString(FString::Printf(TEXT("[E] %s \u00b7 %s%.0f HP"), Name, bEnough ? TEXT("") : TEXT("Need over "), Cost));
	}
	case EDuckChestKind::Twin:
		return FText::FromString(FString::Printf(TEXT("[E] %s (2 relics) \u00b7 %d Gold"), Name, GoldCost));
	case EDuckChestKind::Gamble:
		return FText::FromString(FString::Printf(TEXT("[E] %s (0-2 relics) \u00b7 %d Gold"), Name, GoldCost));
	default:
		return FText::FromString(FString::Printf(TEXT("[E] %s \u00b7 %d Gold"), Name, GoldCost));
	}
}

void ADuckLootChest::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	OpenChest(Interactor, nullptr);
}

UDuckRelicData* ADuckLootChest::GetStackOffer(ADuckPlayerCharacter* Interactor) const
{
	if (bGuaranteedRareOrBetter || bEquipmentChest || Kind != EDuckChestKind::Relic || !CanInteract_Implementation(Interactor)) return nullptr;
	const auto* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	const auto* Relics = PS ? PS->GetRelicComponent() : nullptr;
	if (!Relics) return nullptr;

	// Only offer the second and third copies. Random drops can still stack further.
	TArray<UDuckRelicData*, TInlineAllocator<32>> Eligible;
	for (const FDuckRelicEntry& Entry : Relics->Relics.Entries)
	{
		if (Entry.Relic && !Entry.Relic->RelicId.IsNone() && !Entry.Relic->IsSacrifice() && Entry.StackCount > 0 && Entry.StackCount < 3)
		{
			Eligible.Add(Entry.Relic.Get());
		}
	}
	if (Eligible.IsEmpty()) return nullptr;
	// Fast array order and FName indices can differ between peers.
	Eligible.Sort([](const UDuckRelicData& A, const UDuckRelicData& B) { return A.RelicId.LexicalLess(B.RelicId); });
	return Eligible[StackSeed % Eligible.Num()];
}

void ADuckLootChest::TryStackRelic(ADuckPlayerCharacter* Interactor, FName RelicId, int32 ExpectedStacks, int32 ExpectedCost)
{
	if (!HasAuthority() || GoldCost != ExpectedCost) return;
	UDuckRelicData* Offer = GetStackOffer(Interactor);
	if (!Offer || Offer->RelicId != RelicId) return;
	const auto* Relics = Interactor->GetPlayerState<ADuckPlayerState>()->GetRelicComponent();
	if (Relics->GetRelicStacks(Offer) != ExpectedStacks) return;
	OpenChest(Interactor, Offer);
}

void ADuckLootChest::Rob()
{
	if (!HasAuthority() || bIsOpened) return;
	bIsOpened = true;
	OnRep_Opened();
}

void ADuckLootChest::OpenChest(ADuckPlayerCharacter* Interactor, UDuckRelicData* SelectedRelic)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;

	ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	UDuckContentRegistry* Registry = UDuckContentRegistry::Get(GetWorld());
	if (!Inv || !Registry || Inv->Gold < GoldCost) return;
	const float HealthCost = GetHealthCost(Interactor);
	const float Health = PS->GetDuckAttributeSet()->GetHealth();
	if (HealthCost > 0.f && Health <= HealthCost) return;

	const bool bEquipment = bEquipmentChest && !bGuaranteedRareOrBetter;
	const float Burst = GetBurstSeconds();
	const FVector SpawnLoc = GetActorLocation() + FVector(0.f, 0.f, 60.f * BaseMeshScale);
	TArray<ADuckLootPickup*> Pickups;
	UDuckRelicComponent* Recipient = SelectedRelic ? PS->GetRelicComponent() : nullptr;
	if (SelectedRelic)
	{
		if (!Recipient || bEquipmentChest || bGuaranteedRareOrBetter) return;
	}
	else
	{
		// Never charge when the pool is empty or substitute a reward from the other pool.
		const float Chance = SacrificeChance >= 0.f ? SacrificeChance : DuckBalance::RewardRules().SacrificeChancePercent / 100.f;
		const int32 Count = bEquipment ? 1 : RollRelicCount();
		for (int32 I = 0; I < Count; ++I)
		{
			UDuckItemData* Equipment = bEquipment ? Registry->GetRandomActiveItem(Inv->ActiveItem) : nullptr;
			UDuckRelicData* Relic = bEquipment ? nullptr : bGuaranteedRareOrBetter
				? Registry->RollRelic(DuckBalance::RelicRules().LargeChestChances) : Registry->GetRandomRelic();
			if (Relic && FMath::FRand() < Chance) Relic = Registry->GetSacrifice(Relic->Rarity);

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Pickup = Equipment || Relic ? GetWorld()->SpawnActor<ADuckLootPickup>(SpawnLoc, FRotator::ZeroRotator, Params) : nullptr;
			if (!Pickup)
			{
				for (auto* Earlier : Pickups) Earlier->Destroy();
				return;
			}
			if (Equipment) Pickup->InitAsActiveItem(Equipment);
			else Pickup->InitAsRelic(Relic);
			Pickups.Add(Pickup);
		}
	}
	if (!Inv->SpendGold(GoldCost))
	{
		for (auto* Pickup : Pickups) Pickup->Destroy();
		return;
	}
	if (HealthCost > 0.f)
	{
		PS->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Health - HealthCost);
		Interactor->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"), SpawnLoc, 0.7f, 0.8f);
	}

	bIsOpened = true;
	OnRep_Opened();
	PS->CountFeat(EDuckFeat::RunChests);
	++PS->RunStats.Chests;
	if (auto* ASC = PS->GetDuckASC())
	{
		FGameplayEventData Event;
		Event.EventTag = DuckTags::Event_Combat_OnChestOpened;
		Event.Instigator = Interactor;
		Event.Target = this;
		ASC->HandleGameplayEvent(Event.EventTag, &Event);
	}
	auto AfterBurst = [this, Burst, Interactor](float Later, TFunction<void(ADuckPlayerCharacter&)> Act)
	{
		FTimerHandle Timer;
		GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [Hero = TWeakObjectPtr<ADuckPlayerCharacter>(Interactor), Act = MoveTemp(Act)]()
		{
			if (Hero.IsValid()) Act(*Hero);
		}), Burst + Later, false);
	};
	if (Recipient)
	{
		// Count the copy immediately so it cannot be stockpiled on the ground or passed to a teammate.
		Recipient->AddRelic(SelectedRelic, 1);
		AfterBurst(0.f, [SelectedRelic, SpawnLoc](ADuckPlayerCharacter& Hero)
		{
			const auto* Owner = Hero.GetPlayerState<ADuckPlayerState>();
			if (auto* PC = Cast<ADuckPlayerController>(Hero.GetController()); PC && Owner)
			{
				PC->ClientNotifyRelicAcquired(SelectedRelic, Owner->GetRelicComponent()->GetRelicStacks(SelectedRelic));
			}
			Hero.MulticastPlayItemReceive(SpawnLoc, DuckColors::GetRarityColor(SelectedRelic->Rarity));
		});
	}
	else if (Pickups.IsEmpty())
	{
		// The gamble lost: a dull thud tells the player it was not a bug.
		AfterBurst(0.25f, [SpawnLoc](ADuckPlayerCharacter& Hero)
		{
			Hero.MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ChestEmpty.SFX_ChestEmpty"), SpawnLoc, 0.9f, 1.f);
			Hero.MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), SpawnLoc, 0.7f, 0.6f);
		});
	}
	const FVector TowardPlayer = (Interactor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	for (int32 I = 0; I < Pickups.Num(); ++I)
	{
		// Beside the hero, not on top. A second one goes to the other side.
		const FVector Toss = TowardPlayer.RotateAngleAxis(I ? 38.f : -38.f, FVector::UpVector);
		// A second one follows a moment later, so both can be seen and heard.
		Pickups[I]->LaunchAfter(Burst + 0.04f + 0.22f * I, Toss * 140.f + FVector(0.f, 0.f, 620.f));
	}
}
