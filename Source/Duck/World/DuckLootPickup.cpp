#include "World/DuckLootPickup.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckParty.h"
#include "Core/DuckPlayerController.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "UI/DuckIconPaths.h"
#include "Components/MaterialBillboardComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ScopeExit.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckWorldBuilder.h"
#include "GameFramework/GameStateBase.h"

namespace
{
	/** The bell in the sound of a Sacrifice strikes this long after it began to rise. */
	constexpr float SacrificeBell = 1.25f;
	constexpr float RiseSeconds = 0.55f;
	constexpr float HoverZ = 108.f;
	constexpr float OrbZ = 22.f;
	constexpr int32 TailSparks = 16;
	constexpr float TailSeconds = 0.26f;
}

ADuckLootPickup::ADuckLootPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(30000.f));	// In view across a wide valley
	SetReplicateMovement(true);

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(110.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	// Carved stone loot/relic pedestal (min_z = 0.0, preserves imported materials)
	PedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalMesh"));
	PedestalMesh->SetupAttachment(InteractSphere);
	PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PedestalMesh->SetRelativeLocation(FVector::ZeroVector);
	PedestalMesh->SetRelativeScale3D(FVector(0.95f));
	PedestalMesh->SetVisibility(false);

	// Smaller glowing floating orb/crystal hovering above the pedestal
	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(InteractSphere);
	CoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CoreMesh->SetRelativeScale3D(FVector(0.28f));

	// Thin tasteful vertical rarity shimmer beam
	RarityBeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RarityBeamMesh"));
	RarityBeamMesh->SetupAttachment(InteractSphere);
	RarityBeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, 175.f));
	RarityBeamMesh->SetRelativeScale3D(FVector(0.045f, 0.045f, 3.2f));
	RarityBeamMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded()) CoreMesh->SetStaticMesh(SphereMesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded()) RarityBeamMesh->SetStaticMesh(CylMesh.Object);
}

void ADuckLootPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckLootPickup, PickupKind);
	DOREPLIFETIME(ADuckLootPickup, Amount);
	DOREPLIFETIME(ADuckLootPickup, ItemData);
	DOREPLIFETIME(ADuckLootPickup, RelicData);
	DOREPLIFETIME(ADuckLootPickup, InteractableTime);
	DOREPLIFETIME(ADuckLootPickup, LootState);
}

void ADuckLootPickup::BeginPlay()
{
	Super::BeginPlay();
	BaseLocation = GetActorLocation();
	LaunchVelocity = FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(240.f, 360.f));
	RefreshVisuals();
}

void ADuckLootPickup::OnRep_PickupData()
{
	RefreshVisuals();
}

void ADuckLootPickup::InitAsGold(int32 InGold)
{
	PickupKind = EDuckPickupKind::Gold;
	Amount = FMath::Max(1, InGold);
	RefreshVisuals();
}

void ADuckLootPickup::InitAsActiveItem(UDuckItemData* InItem)
{
	PickupKind = EDuckPickupKind::ActiveItem;
	ItemData = InItem;
	Amount = 1;
	StartFall();
	RefreshVisuals();
}

void ADuckLootPickup::InitAsRelic(UDuckRelicData* InRelic)
{
	PickupKind = EDuckPickupKind::Relic;
	RelicData = InRelic;
	Amount = 1;
	StartFall();
	RefreshVisuals();
}

void ADuckLootPickup::SetLaunchVelocity(const FVector& InVelocity)
{
	LaunchVelocity = InVelocity;
	bSettled = false;
}

void ADuckLootPickup::LaunchAfter(float Seconds, const FVector& InVelocity)
{
	SetLaunchVelocity(InVelocity);
	HeldSeconds = Seconds;
	LootState = EDuckLootState::Held;
	RefreshVisuals();
}

void ADuckLootPickup::StartFall()
{
	LootState = EDuckLootState::Falling;
	// High enough to follow with the eyes
	LaunchVelocity.Z += 200.f;
}

EDuckRarity ADuckLootPickup::GetRarity() const
{
	return ItemData ? ItemData->Rarity : RelicData ? RelicData->Rarity : EDuckRarity::Common;
}

bool ADuckLootPickup::IsSacrifice() const
{
	return RelicData && RelicData->IsSacrifice();
}

void ADuckLootPickup::HideUntilShown()
{
	CoreScale = CoreMesh->GetRelativeScale3D();
	if (LootState == EDuckLootState::Shown) return;
	CoreMesh->SetVisibility(false);
	PedestalMesh->SetVisibility(false);
	RarityBeamMesh->SetVisibility(false);
	// Its halo already flies along in the colour of the rarity.
	if (auto* Aura = FindComponentByClass<UMaterialBillboardComponent>()) Aura->SetVisibility(LootState == EDuckLootState::Falling);
}

UStaticMeshComponent* ADuckLootPickup::AddSpark(float Scale, float Glow)
{
	auto* Spark = NewObject<UStaticMeshComponent>(this);
	Spark->SetupAttachment(InteractSphere);
	Spark->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Spark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Spark->SetCastShadow(false);
	Spark->SetRelativeLocation(FVector(0.f, 0.f, OrbZ));
	Spark->SetRelativeScale3D(FVector(Scale));
	if (auto* Light = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")))
	{
		const FLinearColor Color = DuckColors::GetRarityColor(GetRarity()) * Glow;
		auto* MID = UMaterialInstanceDynamic::Create(Light, this);
		MID->SetVectorParameterValue(TEXT("Color"), Color);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
		Spark->SetMaterial(0, MID);
	}
	Spark->RegisterComponent();
	return Spark;
}

void ADuckLootPickup::MoveTail(float DeltaTime)
{
	// The path is kept at an even pace, so the tail is as long at 30 frames a second as at 200.
	const FVector Head = GetActorLocation() + FVector(0.f, 0.f, OrbZ);
	if (FallPath.IsEmpty()) FallPath.Init(Head, TailSparks + 1);
	const float Step = FMath::Min(1.f, DeltaTime * TailSparks / TailSeconds);
	FVector Before = Head;
	for (int32 I = 0; I < FallPath.Num(); ++I)
	{
		const FVector Old = FallPath[I];
		FallPath[I] = I == 0 ? Head : FMath::Lerp(Old, Before, Step);
		Before = I == 0 ? Head : Old;
	}
	for (int32 I = 0; I < FallTail.Num(); ++I) FallTail[I]->SetWorldLocation(FallPath[I + 1]);
}

void ADuckLootPickup::PlayState()
{
	// Whoever joins later finds it lying there.
	const EDuckLootState Before = SeenState.Get(EDuckLootState::Shown);
	SeenState = LootState;
	if (Before != LootState) RefreshVisuals();
	if (LootState == EDuckLootState::Falling)
	{
		const EDuckRarity Rarity = GetRarity();
		const float Tier = static_cast<float>(Rarity);
		const FLinearColor Color = DuckColors::GetRarityColor(Rarity);
		FallOrb = AddSpark(0.17f + 0.025f * Tier, 2.f);
		for (int32 I = 0; I < TailSparks; ++I) FallTail.Add(AddSpark((0.15f + 0.02f * Tier) * (1.f - (I + 0.5f) / TailSparks), 0.9f));

		FallLight = NewObject<UPointLightComponent>(this);
		FallLight->SetupAttachment(FallOrb);
		FallLight->SetCastShadows(false);
		FallLight->SetLightColor(Color);
		FallLight->SetAttenuationRadius(420.f);
		FallLight->SetIntensity(3500.f + 2500.f * Tier);
		FallLight->RegisterComponent();

		constexpr const TCHAR* Falls[] = {TEXT("/Game/Duck/Audio/SFX_LootFallCommon.SFX_LootFallCommon"), TEXT("/Game/Duck/Audio/SFX_LootFallRare.SFX_LootFallRare"),
			TEXT("/Game/Duck/Audio/SFX_LootFallEpic.SFX_LootFallEpic"), TEXT("/Game/Duck/Audio/SFX_LootFallLegendary.SFX_LootFallLegendary")};
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), IsSacrifice() ? TEXT("/Game/Duck/Audio/SFX_SacrificeRise.SFX_SacrificeRise") : Falls[static_cast<uint8>(Rarity)],
			GetActorLocation(), 1.f, 1.f, 0.02f);
	}
	else if (LootState == EDuckLootState::Shown && Before != EDuckLootState::Shown)
	{
		ShownAge = 0.f;
		PlayLanding();
		if (FallOrb) FallOrb->DestroyComponent();
		if (FallLight) FallLight->DestroyComponent();
		for (auto& Spark : FallTail) Spark->DestroyComponent();
		FallTail.Reset();
		FallOrb = nullptr;
		FallLight = nullptr;
	}
}

void ADuckLootPickup::PlayLanding() const
{
	const EDuckRarity Rarity = GetRarity();
	const float Tier = static_cast<float>(Rarity);
	const FLinearColor Color = DuckColors::GetRarityColor(Rarity);
	const FVector Ground = GetActorLocation() + FVector(0.f, 0.f, 12.f);
	const FVector Middle = GetActorLocation() + FVector(0.f, 0.f, 70.f);
	if (IsSacrifice())
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), Ground, Color, 30.f, 420.f, 0.6f, EDuckVfxShape::ShockwaveRing);
		ADuckVfxBurst::SpawnBurst(GetWorld(), Middle, Color, 20.f, 240.f, 0.45f, EDuckVfxShape::SphereBurst);
		return;
	}
	ADuckVfxBurst::SpawnBurst(GetWorld(), Ground, Color, 15.f, 120.f + 55.f * Tier, 0.35f + 0.05f * Tier, EDuckVfxShape::ShockwaveRing);
	ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"), Middle, FRotator::ZeroRotator, FVector(0.6f + 0.2f * Tier), Color);
	// The better the loot, the bigger the fanfare.
	constexpr const TCHAR* Fanfares[] = {TEXT("/Game/Duck/Audio/SFX_LootCommon.SFX_LootCommon"), TEXT("/Game/Duck/Audio/SFX_LootRare.SFX_LootRare"),
		TEXT("/Game/Duck/Audio/SFX_LootEpic.SFX_LootEpic"), TEXT("/Game/Duck/Audio/SFX_LootLegendary.SFX_LootLegendary")};
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), Fanfares[static_cast<uint8>(Rarity)], Middle, 0.9f, 1.f, 0.f);
}

UStaticMesh* ADuckLootPickup::LoadModel(const TCHAR* IconPath)
{
	FString Key = FPackageName::ObjectPathToObjectName(FString(IconPath));
	Key.RemoveFromStart(TEXT("T_Icon_"));
	const FString ModelPath = FString::Printf(TEXT("/Game/Duck/Meshes/SM_Loot_%s.SM_Loot_%s"), *Key, *Key);
	if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *ModelPath)) return Model;
	UE_LOG(LogTemp, Warning, TEXT("No pickup model at %s. Showing the missing marker."), *ModelPath);
	return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Loot_Missing.SM_Loot_Missing"));
}

void ADuckLootPickup::RefreshVisuals()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	ON_SCOPE_EXIT { HideUntilShown(); };

	// Only the aura faces the camera. The mesh and HUD icon share a single asset key.
	UMaterialBillboardComponent* Aura = FindComponentByClass<UMaterialBillboardComponent>();
	const bool bItem = PickupKind == EDuckPickupKind::ActiveItem;
	const bool bRelic = PickupKind == EDuckPickupKind::Relic;
	const TCHAR* Path = bItem ? DuckIconPaths::ForItem(ItemData) :
		(bRelic ? DuckIconPaths::ForRelic(RelicData) : nullptr);
	if (Path)
	{
		UStaticMesh* Model = LoadModel(Path);
		if (Model)
		{
			// A pickup starts as currency. Clear the orb's emissive override before using enamel slots.
			CoreMesh->EmptyOverrideMaterials();
			CoreMesh->SetStaticMesh(Model);
			CoreMesh->SetRelativeScale3D(FVector::OneVector);
			CoreMesh->SetVisibility(true);
			PedestalMesh->SetVisibility(false);
			RarityBeamMesh->SetVisibility(false);
			if (!Aura)
			{
				if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_LootBillboard.M_LootBillboard")))
				{
					Aura = NewObject<UMaterialBillboardComponent>(this, TEXT("LootAura"));
					Aura->SetupAttachment(CoreMesh);
					Aura->SetAbsolute(false, true, true);
					Aura->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Aura->SetCastShadow(false);
					Aura->AddElement(UMaterialInstanceDynamic::Create(Glow, this), nullptr, false, 70.f, 70.f, nullptr);
					Aura->RegisterComponent();
				}
			}
			const float CenterZ = Model->GetBounds().Origin.Z;
			CoreMesh->SetRelativeLocation(FVector(0.f, 0.f, 108.f - CenterZ));
			if (Aura)
			{
				Aura->SetRelativeLocation(FVector(0.f, 0.f, CenterZ));
				Aura->SetVisibility(true);
				if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Aura->GetMaterial(0)))
				{
					const EDuckRarity Tier = bItem ? ItemData->Rarity : RelicData->Rarity;
					MID->SetVectorParameterValue(TEXT("AuraColor"), DuckColors::GetRarityColor(Tier));
					MID->SetScalarParameterValue(TEXT("RarityTier"), static_cast<float>(Tier));
				}
			}
			return;
		}
	}

	// Auto-collected currency and fallback while replicated data is unresolved.
	if (Aura) Aura->SetVisibility(false);
	CoreMesh->SetVisibility(true);
	FLinearColor Color = FLinearColor(1.0f, 0.84f, 0.14f, 1.f);
	bool bShowBeam = true;
	bool bShowPedestal = false;

	switch (PickupKind)
	{
	case EDuckPickupKind::Gold:
		Color = FLinearColor(1.0f, 0.82f, 0.12f, 1.f);
		if (CoreMesh) CoreMesh->SetRelativeScale3D(FVector(0.20f, 0.20f, 0.12f));
		bShowBeam = false;
		bShowPedestal = false;
		break;
	case EDuckPickupKind::ActiveItem:
		Color = ItemData ? DuckColors::GetRarityColor(ItemData->Rarity) : FLinearColor::White;
		if (CoreMesh)
		{
			if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				CoreMesh->SetStaticMesh(Sphere);
			}
			CoreMesh->SetRelativeScale3D(FVector(0.26f, 0.26f, 0.34f));
		}
		bShowBeam = true;
		bShowPedestal = true;
		break;
	case EDuckPickupKind::Relic:
		Color = RelicData ? DuckColors::GetRarityColor(RelicData->Rarity) : FLinearColor(0.25f, 0.9f, 1.f, 1.f);
		if (CoreMesh)
		{
			if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				CoreMesh->SetStaticMesh(Sphere);
			}
			CoreMesh->SetRelativeScale3D(FVector(0.28f));
		}
		bShowBeam = true;
		bShowPedestal = true;
		break;
	}

	// Load carved stone SM_LootPedestal preserving imported materials
	if (PedestalMesh)
	{
		if (bShowPedestal)
		{
			if (UStaticMesh* CustomPedestal = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_LootPedestal.SM_LootPedestal")))
			{
				PedestalMesh->SetStaticMesh(CustomPedestal);
				PedestalMesh->SetVisibility(true);
			}
			else
			{
				PedestalMesh->SetVisibility(false);
			}
		}
		else
		{
			PedestalMesh->SetVisibility(false);
		}
	}

	if (RarityBeamMesh)
	{
		RarityBeamMesh->SetVisibility(bShowBeam);
	}

	// Glowing orb/crystal material
	UMaterialInterface* CoreMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!CoreMat)
	{
		CoreMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (CoreMat && CoreMesh)
	{
		if (UMaterialInstanceDynamic* CoreMID = UMaterialInstanceDynamic::Create(CoreMat, this))
		{
			CoreMID->SetVectorParameterValue(TEXT("Color"), Color * 2.2f);
			CoreMID->SetVectorParameterValue(TEXT("BaseColor"), Color);
			CoreMID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 4.2f);
			CoreMesh->SetMaterial(0, CoreMID);
		}
	}

	// Translucent vertical rarity shimmer beam
	UMaterialInterface* BeamMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	if (!BeamMat) BeamMat = CoreMat;
	if (BeamMat && RarityBeamMesh)
	{
		if (UMaterialInstanceDynamic* BeamMID = UMaterialInstanceDynamic::Create(BeamMat, this))
		{
			BeamMID->SetVectorParameterValue(TEXT("ShieldColor"), Color);
			BeamMID->SetScalarParameterValue(TEXT("OpacityScale"), 0.42f);
			BeamMID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.2f);
			BeamMID->SetScalarParameterValue(TEXT("RimPower"), 1.5f);
			BeamMID->SetVectorParameterValue(TEXT("Color"), Color * 1.4f);
			BeamMID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 2.4f);
			RarityBeamMesh->SetMaterial(0, BeamMID);
		}
	}
}

void ADuckLootPickup::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	BobTime += DeltaTime;
	const bool bEquipment = PickupKind == EDuckPickupKind::ActiveItem || PickupKind == EDuckPickupKind::Relic;
	float HoverBaseZ = bEquipment ? HoverZ : 32.f;

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (!SeenState.IsSet() || *SeenState != LootState) PlayState();
		if (ShownAge < RiseSeconds)
		{
			// It grows out of the light on the ground and swings past its size once.
			ShownAge += DeltaTime;
			const float Left = 1.f - FMath::Clamp(ShownAge / RiseSeconds, 0.f, 1.f);
			const float Grown = 1.f - FMath::Pow(Left, 2.f) * FMath::Cos((1.f - Left) * PI * 1.6f);
			CoreMesh->SetRelativeScale3D(CoreScale * FMath::Max(0.05f, Grown));
			HoverBaseZ = FMath::Lerp(30.f, HoverZ, Grown);
		}
		if (FallOrb)
		{
			FallOrb->SetRelativeScale3D(FVector((0.17f + 0.025f * static_cast<float>(GetRarity())) * (1.f + 0.14f * FMath::Sin(BobTime * 24.f))));
			MoveTail(DeltaTime);
		}
	}
	if (CoreMesh)
	{
		const float CenterZ = bEquipment && CoreMesh->GetStaticMesh() ? CoreMesh->GetStaticMesh()->GetBounds().Origin.Z : 0.f;
		CoreMesh->AddLocalRotation(FRotator(0.f, (bEquipment ? 62.f : 115.f) * DeltaTime, 0.f));
		if (LootState != EDuckLootState::Shown) HoverBaseZ = OrbZ;	// The halo hangs on the hidden model.
		CoreMesh->SetRelativeLocation(FVector(0.f, 0.f, HoverBaseZ - CenterZ + (IsShown() ? FMath::Sin(BobTime * 3.4f) * 10.f : 0.f)));
	}

	if (!HasAuthority()) return;

	if (LootState == EDuckLootState::Held)
	{
		HeldSeconds -= DeltaTime;
		if (HeldSeconds > 0.f) return;
		LootState = EDuckLootState::Falling;
		ForceNetUpdate();
		return;
	}
	FallAge += DeltaTime;

	// Pop-out bounce physics settling flush onto rolling terrain
	if (!bSettled)
	{
		auto* Paths = UDuckPathfinder::Get(GetWorld());
		if (Paths && !Paths->Covers(GetActorLocation())) Paths = nullptr;
		LaunchVelocity.Z -= 980.f * DeltaTime;
		FVector NextLoc = GetActorLocation() + LaunchVelocity * DeltaTime;

		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		// It must not come to rest on a hero's head.
		for (TActorIterator<ADuckCharacterBase> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
		if (LaunchVelocity.Z < 0.f && GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0.f, 0.f, 40.f), NextLoc - FVector(0.f, 0.f, 45.f), ECC_WorldStatic, Params))
		{
			// SM_LootPedestal has min_z = 0.0 so flush with terrain; loose Gold/Shards sit slightly above ground
			const float GroundOffset = (PickupKind == EDuckPickupKind::Relic || PickupKind == EDuckPickupKind::ActiveItem) ? 0.f : 16.f;
			NextLoc = Hit.ImpactPoint + FVector(0.f, 0.f, GroundOffset);
			bSettled = true;
		}
		else if (FallAge > (Paths ? 4.f : 1.8f))
		{
			bSettled = true;
		}
		// Loot that went over a cliff comes back to the closest ground a hero can walk to.
		FVector Feet;
		if (Paths && PickupKind != EDuckPickupKind::Gold && (bSettled || NextLoc.Z < ADuckWorldBuilder::MinLandZ) &&
			!Paths->IsReachable(NextLoc) && Paths->FindStandingSpot(FVector2D(NextLoc), 6000., Feet, 0., NextLoc.Z < ADuckWorldBuilder::MinLandZ ? nullptr : &NextLoc.Z))
		{
			NextLoc = Feet;
			bSettled = true;
		}
		SetActorLocation(NextLoc);
	}
	if (bSettled && LootState == EDuckLootState::Falling && (!IsSacrifice() || FallAge >= SacrificeBell))
	{
		LootState = EDuckLootState::Shown;
		ForceNetUpdate();
	}

	// Auto-collect Gold from any distance: brief pop-up, then fast accelerating homing to nearest living player
	if (PickupKind == EDuckPickupKind::Gold && BobTime > 0.20f)
	{
		ADuckPlayerCharacter* NearestPlayer = nullptr;
		float BestDistSq = TNumericLimits<float>::Max();
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			ADuckPlayerCharacter* Player = *It;
			if (!Player || Player->IsDead()) continue;
			const float DistSq = FVector::DistSquared(GetActorLocation(), Player->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				NearestPlayer = Player;
			}
		}

		if (NearestPlayer)
		{
			bSettled = true;
			const FVector TargetLoc = NearestPlayer->GetActorLocation() + FVector(0.f, 0.f, 40.f);
			const float Dist = FVector::Dist(GetActorLocation(), TargetLoc);
			const float Speed = FMath::Clamp(FMath::Max(1400.f + (BobTime - 0.20f) * 2000.f, Dist * 2.4f), 1400.f, 6500.f);
			const float Step = Speed * DeltaTime;
			if (Dist <= FMath::Max(115.f, Step) || BobTime >= 1.5f)
			{
				Interact_Implementation(NearestPlayer);
				return;
			}
			const FVector Dir = (TargetLoc - GetActorLocation()) / Dist;
			SetActorLocation(GetActorLocation() + Dir * Step);
		}
	}
}

bool ADuckLootPickup::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	if (PickupKind == EDuckPickupKind::Gold || !IsShown()) return false;
	const AGameStateBase* GS = GetWorld()->GetGameState();
	return Interactor && !Interactor->IsDead() && (!GS || GS->GetServerWorldTimeSeconds() >= InteractableTime);
}

FText ADuckLootPickup::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	switch (PickupKind)
	{
	case EDuckPickupKind::Gold:
		return FText::GetEmpty();
	case EDuckPickupKind::ActiveItem:
	{
		const FString ItemName = ItemData ? ItemData->DisplayName.ToString() : TEXT("Equipment");
		const ADuckPlayerState* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
		const UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
		if (Inv && Inv->ActiveItem)
		{
			return FText::FromString(FString::Printf(TEXT("[E] %s · replaces %s"), *ItemName, *Inv->ActiveItem->DisplayName.ToString()));
		}
		return FText::FromString(FString::Printf(TEXT("[E] %s"), *ItemName));
	}
	case EDuckPickupKind::Relic:
		return FText::FromString(FString::Printf(TEXT("[E] %s"),
			RelicData ? *RelicData->DisplayName.ToString() : TEXT("Relic")));
	default:
		return FText::FromString(TEXT("[E] Take"));
	}
}

void ADuckLootPickup::PayParty() const
{
	const AGameStateBase* GS = GetWorld()->GetGameState();
	if (!GS) return;
	// The coin flies to one player but everyone is paid, downed or not. A late
	// joiner still picking a champion isn't in the party yet.
	const int32 Share = DuckParty::GoldPerMember(Amount, DuckParty::Size(GetWorld()));
	for (APlayerState* Member : GS->PlayerArray)
	{
		const ADuckPlayerState* PS = Cast<ADuckPlayerState>(Member);
		if (!PS || PS->IsOnlyASpectator() || PS->IsChoosingChampion()) continue;
		if (UDuckInventoryComponent* Inventory = PS->GetInventoryComponent()) Inventory->AddGold(Share);
	}
}

void ADuckLootPickup::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	// Two presses can land in one frame. Only the first takes it.
	if (!HasAuthority() || IsActorBeingDestroyed() || !Interactor || Interactor->IsDead()) return;

	ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	if (!PS) return;

	ADuckPlayerController* PC = Cast<ADuckPlayerController>(Interactor->GetController());
	FLinearColor BurstColor = FLinearColor(1.f, 0.85f, 0.2f, 1.f);
	bool bTriggerItemReceiveAnim = false;

	switch (PickupKind)
	{
	case EDuckPickupKind::Gold:
		PayParty();
		break;
	case EDuckPickupKind::ActiveItem:
		if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
		{
			if (ItemData)
			{
				// Only one active item can be carried: the old one pops out, away from the player
				if (UDuckItemData* Replaced = Inv->SetActiveItem(ItemData))
				{
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (ADuckLootPickup* Dropped = GetWorld()->SpawnActor<ADuckLootPickup>(GetActorLocation() + FVector(0.f, 0.f, 60.f), FRotator::ZeroRotator, Params))
					{
						Dropped->InitAsActiveItem(Replaced);
						Dropped->ShowAtOnce();
						Dropped->RefreshVisuals();
						FVector TossDir = (GetActorLocation() - Interactor->GetActorLocation()).GetSafeNormal2D();
						if (TossDir.IsNearlyZero()) TossDir = Interactor->GetActorForwardVector();
						Dropped->SetLaunchVelocity(TossDir * 190.f + FVector(0.f, 0.f, 260.f));
						if (const AGameStateBase* GS = GetWorld()->GetGameState())
						{
							Dropped->InteractableTime = GS->GetServerWorldTimeSeconds() + 0.6;
						}
					}
				}
				BurstColor = DuckColors::GetRarityColor(ItemData->Rarity);
				bTriggerItemReceiveAnim = true;
				if (PC)
				{
					PC->ClientNotifyItemAcquired(ItemData);
				}
			}
		}
		break;
	case EDuckPickupKind::Relic:
		if (UDuckRelicComponent* RelicComp = PS->GetRelicComponent())
		{
			if (RelicData)
			{
				RelicComp->AddRelic(RelicData, 1);
				const int32 NewStackCount = RelicComp->GetRelicStacks(RelicData);
				BurstColor = DuckColors::GetRarityColor(RelicData->Rarity);
				bTriggerItemReceiveAnim = true;
				if (PC)
				{
					PC->ClientNotifyRelicAcquired(RelicData, NewStackCount);
				}
			}
		}
		break;
	}

	if (bTriggerItemReceiveAnim)
	{
		Interactor->MulticastPlayItemReceive(GetActorLocation(), BurstColor);
	}
	else
	{
		Interactor->MulticastSpawnVfx(GetActorLocation(), BurstColor, 15.f, 120.f, 0.25f, EDuckVfxShape::SphereBurst);
	}
	Destroy();
}
