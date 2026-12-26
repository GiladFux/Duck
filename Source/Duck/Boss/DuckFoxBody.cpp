#include "Boss/DuckFoxBody.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

UDuckFoxBody::UDuckFoxBody()
{
	SetIsReplicatedByDefault(true);
}

UDuckFoxBody* UDuckFoxBody::AddTo(ACharacter& Character)
{
	Character.GetCapsuleComponent()->InitCapsuleSize(Radius, HalfHeight);
	Character.GetCapsuleComponent()->CanCharacterStepUpOn = ECB_No;
	Character.GetCharacterMovement()->bOrientRotationToMovement = false;
	UDuckFoxBody* Body = Character.CreateDefaultSubobject<UDuckFoxBody>(TEXT("FoxBody"));
	Body->SetupAttachment(Character.GetCapsuleComponent());
	Body->SetRelativeLocation(FVector(0.f, 0.f, -HalfHeight));
	return Body;
}

void UDuckFoxBody::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Each machine builds its own transient meshes and light in BuildParts.
	// Only the pose state is shared. The local children have no network IDs.
	DISABLE_REPLICATED_PRIVATE_PROPERTY(USceneComponent, AttachChildren);
	DOREPLIFETIME(UDuckFoxBody, Look);
}

void UDuckFoxBody::BeginPlay()
{
	Super::BeginPlay();
	Solid = Look.bGone ? 0.f : 1.f;
	Show(Look, true);
	SetVisibilityAlpha(Solid);
}

void UDuckFoxBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float Wanted = Look.bGone ? 0.f : 1.f;
	if (Solid == Wanted) return;
	Solid = FMath::FInterpConstantTo(Solid, Wanted, DeltaTime, 3.2f);
	SetVisibilityAlpha(Solid);
}

void UDuckFoxBody::Strike(EDuckFoxPose InPose, float Duration)
{
	const FDuckFoxLook Old = Look;
	Look.Pose = InPose;
	Look.Duration = Duration;
	++Look.Serial;
	Changed(Old);
}

void UDuckFoxBody::Light(int32 Tails)
{
	if (Look.LitTails == Tails) return;
	const FDuckFoxLook Old = Look;
	Look.LitTails = Tails;
	Changed(Old);
}

void UDuckFoxBody::SetGone(bool bGone)
{
	if (Look.bGone == bGone) return;
	const FDuckFoxLook Old = Look;
	Look.bGone = bGone;
	Changed(Old);
}

void UDuckFoxBody::MakeMirage()
{
	const FDuckFoxLook Old = Look;
	Look.bMirage = true;
	Changed(Old);
}

void UDuckFoxBody::Changed(const FDuckFoxLook& Old)
{
	if (!HasBegunPlay()) return;
	Show(Old, false);
	GetOwner()->ForceNetUpdate();
}

void UDuckFoxBody::OnRep_Look(const FDuckFoxLook& Old)
{
	if (HasBegunPlay()) Show(Old, false);
}

void UDuckFoxBody::Show(const FDuckFoxLook& Old, bool bAll)
{
	if (bAll || Old.bMirage != Look.bMirage) SetMirage(Look.bMirage);
	if (bAll || Old.LitTails != Look.LitTails) SetLitTails(Look.LitTails);
	if (bAll || Old.Serial != Look.Serial) SetPose(Look.Pose, Look.Duration);
	if (!bAll && Old.bGone == Look.bGone) return;

	GetOwner()->SetActorEnableCollision(!Look.bGone);
	if (bAll || GetNetMode() == NM_DedicatedServer) return;
	const FVector Middle = GetComponentLocation() + FVector(0.f, 0.f, 140.f);
	const FLinearColor Foxfire(1.f, .55f, .13f);
	ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst"), Middle, FRotator::ZeroRotator, FVector(1.5f), Foxfire);
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), GetComponentLocation(), FRotator::ZeroRotator, FVector(3.4f));
	ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), Middle, FRotator(90.f, 0.f, 0.f), FVector(2.f), Foxfire);
}
