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
	const FLinearColor TrimColor = bGuaranteedRareOrBetter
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
		bUsingSplitCustomMesh = true;
		bUsingCustomMesh = true;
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
		bUsingCustomMesh = true;
		bUsingSplitCustomMesh = false;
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
}

void ADuckLootChest::OnRep_Opened()
{
	if (!bIsOpened) return;

	if (RarityBeamMesh)
	{
		RarityBeamMesh->SetVisibility(false);
	}

	bAnimatingOpen = true;
	OpenAnimElapsed = 0.f;

	// Someone joining late receives old chests already open.
	if (!HasActorBegunPlay()) return;

	// Light shaft VFX bursting out of the opened chest
	ADuckVfxBurst::SpawnNiagaraEffect(
		GetWorld(),
		TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"),
		GetActorLocation() + FVector(0.f, 0.f, 62.f),
		FRotator::ZeroRotator,
		FVector(bGuaranteedRareOrBetter ? 1.25f : 0.95f));
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), bGuaranteedRareOrBetter
		? TEXT("/Game/Duck/Audio/SFX_BigChestOpen.SFX_BigChestOpen") : TEXT("/Game/Duck/Audio/SFX_ChestUnlock.SFX_ChestUnlock"),
		GetActorLocation() + FVector(0.f, 0.f, 60.f), 1.f, 1.f, 0.03f);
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

	constexpr float OpenAnimDuration = 0.48f;
	OpenAnimElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(OpenAnimElapsed / OpenAnimDuration, 0.f, 1.f);

	// Elastic back-out curve for crisp lid pop (0 -> -108 deg)
	const float Overshoot = 1.f - FMath::Pow(1.f - Alpha, 3.f) * FMath::Cos(Alpha * PI * 1.5f);
	const float ClampedEase = FMath::Clamp(Overshoot, 0.f, 1.12f);

	// Base pop squash-and-stretch settling smoothly back to rest scale
	const float SquashWave = FMath::Sin(Alpha * PI) * (1.f - Alpha * 0.4f);
	if (BaseMesh)
	{
		const float Sx = BaseMeshScale * (1.f + 0.14f * SquashWave);
		const float Sz = BaseMeshScale * (1.f - 0.16f * SquashWave);
		if (bUsingCustomMesh)
		{
			BaseMesh->SetRelativeScale3D(FVector(Sx, Sx, Sz));
		}
	}

	if (bUsingSplitCustomMesh || !bUsingCustomMesh)
	{
		if (LidHinge)
		{
			// Positive Pitch lifts +X forward lid UP and BACKWARD around rear hinge
			LidHinge->SetRelativeRotation(FRotator(108.f * ClampedEase, 0.f, 0.f));
		}
	}
	else if (BaseMesh)
	{
		BaseMesh->SetRelativeRotation(FRotator(-8.f * Alpha, 0.f, 0.f));
	}

	if (Alpha >= 1.f)
	{
		bAnimatingOpen = false;
		if (BaseMesh && bUsingCustomMesh)
		{
			BaseMesh->SetRelativeScale3D(FVector(BaseMeshScale));
		}
		if ((bUsingSplitCustomMesh || !bUsingCustomMesh) && LidHinge)
		{
			LidHinge->SetRelativeRotation(FRotator(108.f, 0.f, 0.f));
		}
	}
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
	const FVector SpawnLoc = GetActorLocation() + FVector(0.f, 0.f, 95.f);
	TArray<ADuckLootPickup*> Pickups;
	EDuckRarity BestLoot = EDuckRarity::Common;
	bool bSacrifice = false;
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
			BestLoot = FMath::Max(BestLoot, Equipment ? Equipment->Rarity : Relic->Rarity);
			bSacrifice |= Relic && Relic->IsSacrifice();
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
	if (Recipient)
	{
		// Count the copy immediately so it cannot be stockpiled on the ground or passed to a teammate.
		Recipient->AddRelic(SelectedRelic, 1);
		if (auto* PC = Cast<ADuckPlayerController>(Interactor->GetController()))
		{
			PC->ClientNotifyRelicAcquired(SelectedRelic, Recipient->GetRelicStacks(SelectedRelic));
		}
		Interactor->MulticastPlayItemReceive(SpawnLoc, DuckColors::GetRarityColor(SelectedRelic->Rarity));
	}
	else if (Pickups.IsEmpty())
	{
		// The gamble lost: a dull thud tells the player it was not a bug.
		Interactor->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ChestEmpty.SFX_ChestEmpty"), SpawnLoc, 0.9f, 1.f);
		Interactor->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), SpawnLoc, 0.7f, 0.6f);
	}
	else if (bSacrifice)
	{
		Interactor->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_SacrificeRise.SFX_SacrificeRise"), SpawnLoc, 1.f, 1.f);
		// The light breaks out when the bell in the sound strikes.
		const FLinearColor Glow = DuckColors::GetRarityColor(BestLoot);
		FTimerHandle Strike;
		GetWorldTimerManager().SetTimer(Strike, FTimerDelegate::CreateWeakLambda(this,
			[this, SpawnLoc, Glow, Hero = TWeakObjectPtr<ADuckPlayerCharacter>(Interactor)]()
			{
				if (!Hero.IsValid()) return;
				Hero->MulticastSpawnVfx(SpawnLoc, Glow, 30.f, 420.f, 0.6f, EDuckVfxShape::ShockwaveRing);
				Hero->MulticastSpawnVfx(SpawnLoc + FVector(0.f, 0.f, 60.f), Glow, 20.f, 240.f, 0.45f, EDuckVfxShape::SphereBurst);
			}), 1.25f, false);
	}
	else
	{
		// The better the loot, the bigger the fanfare.
		const TCHAR* Fanfare = BestLoot == EDuckRarity::Legendary ? TEXT("/Game/Duck/Audio/SFX_LootLegendary.SFX_LootLegendary")
			: BestLoot == EDuckRarity::Epic ? TEXT("/Game/Duck/Audio/SFX_LootEpic.SFX_LootEpic")
			: BestLoot == EDuckRarity::Common ? TEXT("/Game/Duck/Audio/SFX_LootCommon.SFX_LootCommon")
			: TEXT("/Game/Duck/Audio/SFX_LootRare.SFX_LootRare");
		Interactor->MulticastWorldSfx(Fanfare, SpawnLoc, 0.9f, 1.f);
	}
	const FVector TowardPlayer = (Interactor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	for (int32 I = 0; I < Pickups.Num(); ++I)
	{
		// Two relics part to either side of the hero.
		const FVector Toss = Pickups.Num() > 1 ? TowardPlayer.RotateAngleAxis(I ? 42.f : -42.f, FVector::UpVector) : TowardPlayer;
		Pickups[I]->SetLaunchVelocity(Toss * 240.f + FVector(0.f, 0.f, 440.f));
	}

	const FLinearColor Burst = bEquipment ? FLinearColor(0.03f, 0.95f, 1.f) : ChestLook(Kind).Color;
	Interactor->MulticastSpawnVfx(GetActorLocation() + FVector(0.f, 0.f, 65.f), Burst, 20.f, 190.f, 0.35f, EDuckVfxShape::ShockwaveRing);
}
