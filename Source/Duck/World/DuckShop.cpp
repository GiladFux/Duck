#include "World/DuckShop.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Engine/StaticMesh.h"
#include "Haven/DuckHavenComponent.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UI/DuckIconPaths.h"

ADuckShopOffer::ADuckShopOffer()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(30000.f));	// In view across a wide valley

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(60.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	Model = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Model"));
	Model->SetupAttachment(InteractSphere);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADuckShopOffer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckShopOffer, Relic);
	DOREPLIFETIME(ADuckShopOffer, bDuckPower);
	DOREPLIFETIME(ADuckShopOffer, OfferIndex);
	DOREPLIFETIME(ADuckShopOffer, Price);
	DOREPLIFETIME(ADuckShopOffer, bSold);
}

void ADuckShopOffer::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) RefreshPrice();
	OnRep_Relic();
}

void ADuckShopOffer::RefreshPrice()
{
	if (!Relic) return;
	const auto& Rules = DuckBalance::RewardRules();
	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	Price = bDuckPower ? Rules.HavenShopCosts[static_cast<int32>(Relic->Rarity)] : DuckScaling::ComputeChestCost(
		Rules.ShopCosts[static_cast<int32>(Relic->Rarity)], State ? State->ThreatLevel : 1.f);
}

void ADuckShopOffer::OnRep_Relic()
{
	if (GetNetMode() == NM_DedicatedServer || !Relic) return;
	UStaticMesh* Mesh = ADuckLootPickup::LoadModel(DuckIconPaths::ForRelic(Relic));
	Model->SetStaticMesh(Mesh);
	if (!Mesh) return;
	const float CenterZ = Mesh->GetBounds().Origin.Z;
	Model->SetRelativeLocation(FVector(0.f, 0.f, -CenterZ));
	if (!Aura)
	{
		auto* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_LootBillboard.M_LootBillboard"));
		if (!Glow) return;
		Aura = NewObject<UMaterialBillboardComponent>(this, TEXT("Aura"));
		Aura->SetupAttachment(InteractSphere);
		Aura->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Aura->SetCastShadow(false);
		Aura->AddElement(UMaterialInstanceDynamic::Create(Glow, this), nullptr, false, 62.f, 62.f, nullptr);
		Aura->RegisterComponent();
	}
	if (auto* MID = Cast<UMaterialInstanceDynamic>(Aura->GetMaterial(0)))
	{
		MID->SetVectorParameterValue(TEXT("AuraColor"), DuckColors::GetRarityColor(Relic->Rarity));
		MID->SetScalarParameterValue(TEXT("RarityTier"), static_cast<float>(Relic->Rarity));
	}
}

void ADuckShopOffer::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Model->AddLocalRotation(FRotator(0.f, 40.f * DeltaTime, 0.f));

	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	PriceTimer += DeltaTime;
	if (HasAuthority() && !bDuckPower && !bSold && PriceTimer >= 1.f && State && State->StagePhase == EDuckStagePhase::Exploring)
	{
		PriceTimer = 0.f;
		RefreshPrice();
	}

	// Haven stock is per player, so each screen hides only what its own player bought.
	const auto* PC = GetWorld()->GetFirstPlayerController();
	const bool bShow = !IsSoldTo(PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr);
	if (Model->IsVisible() != bShow)
	{
		Model->SetVisibility(bShow);
		if (Aura) Aura->SetVisibility(bShow);
	}
}

bool ADuckShopOffer::IsSoldTo(const ADuckPlayerState* Player) const
{
	return bSold || !Relic || (bDuckPower && Player && Player->GetHaven()->HasBought(OfferIndex));
}

FString ADuckShopOffer::GetPriceLabel() const
{
	return FString::Printf(TEXT("%d %s"), Price, bDuckPower ? TEXT("Duck Power") : TEXT("Gold"));
}

bool ADuckShopOffer::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return Interactor && !Interactor->IsDead() && !IsSoldTo(Interactor->GetPlayerState<ADuckPlayerState>());
}

FText ADuckShopOffer::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	const auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS || !Relic) return FText::GetEmpty();
	const int32 Money = bDuckPower ? PS->GetHaven()->DuckPower : PS->GetInventoryComponent()->Gold;
	return FText::FromString(FString::Printf(TEXT("[E] %s \u00b7 %s%s"), *Relic->DisplayName.ToString(),
		Money < Price ? TEXT("Need ") : TEXT(""), *GetPriceLabel()));
}

void ADuckShopOffer::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;
	auto* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	if (!PS) return;

	if (!(bDuckPower ? PS->GetHaven()->SpendDuckPower(Price) : PS->GetInventoryComponent()->SpendGold(Price)))
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastRefusal > 0.45)
		{
			LastRefusal = Now;
			Interactor->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam"), GetActorLocation(), 0.45f, 0.68f);
		}
		return;
	}
	if (bDuckPower) PS->GetHaven()->MarkBought(OfferIndex);
	else
	{
		bSold = true;
		if (Shop.IsValid()) Shop->SellOut();
	}

	auto* Relics = PS->GetRelicComponent();
	Relics->AddRelic(Relic);
	if (auto* PC = Cast<ADuckPlayerController>(Interactor->GetController()))
	{
		PC->ClientNotifyRelicAcquired(Relic, Relics->GetRelicStacks(Relic));
	}
	Interactor->MulticastPlayItemReceive(GetActorLocation(), DuckColors::GetRarityColor(Relic->Rarity));
}

ADuckShop::ADuckShop()
{
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(30000.f));	// In view across a wide valley

	Stall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stall"));
	SetRootComponent(Stall);
	Stall->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	Merchant = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Merchant"));
	Merchant->SetupAttachment(Stall);
	Merchant->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADuckShop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckShop, Rarity, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckShop, bDuckPower, COND_InitialOnly);
}

void ADuckShop::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Tints[] = {TEXT(""), TEXT("_Rare"), TEXT("_Epic"), TEXT("_Legendary")};
	const FString Mesh = FString(bDuckPower ? TEXT("SM_ShopStall") : TEXT("SM_ShopCart")) + Tints[FMath::Min<int32>(static_cast<int32>(Rarity), 3)];
	Stall->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), *Mesh, *Mesh)));
	// Looks over the counter between two of the relics.
	Merchant->SetRelativeLocation(bDuckPower ? FVector(-90.f, 64.f, 10.f) : FVector(-70.f, 64.f, 70.f));
	Merchant->SetRelativeScale3D(FVector(bDuckPower ? 1.35f : 0.95f));
	Merchant->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_DuckHero.SM_DuckHero")));
}

void ADuckShop::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority())
	{
		for (ADuckShopOffer* Offer : Offers)
		{
			if (IsValid(Offer)) Offer->Destroy();
		}
	}
	Super::EndPlay(Reason);
}

ADuckShop* ADuckShop::Open(UWorld* World, const FTransform& Pose, EDuckRarity Rarity, TConstArrayView<UDuckRelicData*> Relics,
	bool bDuckPower, int32 FirstIndex)
{
	auto* Shop = World->SpawnActorDeferred<ADuckShop>(StaticClass(), Pose, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Shop) return nullptr;
	Shop->Rarity = Rarity;
	Shop->bDuckPower = bDuckPower;
	Shop->FinishSpawning(Pose);

	const int32 Count = FMath::Min(Relics.Num(), Slots);
	for (int32 I = 0; I < Count; ++I)
	{
		// The counter has three places. One relic takes the middle and two take the ends.
		const float Side = Count == 1 ? 0.f : Count == 2 ? I * 2.f - 1.f : I - 1.f;
		const FTransform Spot(Pose.GetRotation(), Pose.TransformPosition(FVector(18.f, Side * 128.f, 142.f)));
		auto* Offer = World->SpawnActorDeferred<ADuckShopOffer>(ADuckShopOffer::StaticClass(), Spot, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Offer) continue;
		Offer->Relic = Relics[I];
		Offer->bDuckPower = bDuckPower;
		Offer->OfferIndex = FirstIndex + I;
		Offer->Shop = Shop;
		Offer->FinishSpawning(Spot);
		Shop->Offers.Add(Offer);
	}
	return Shop;
}

void ADuckShop::SellOut()
{
	for (ADuckShopOffer* Offer : Offers)
	{
		if (IsValid(Offer)) Offer->bSold = true;
	}
}
