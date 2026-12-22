#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.h"
#include "DuckHazardZone.generated.h"

UENUM(BlueprintType)
enum class EDuckHazardVisualStyle : uint8
{
	Standard,           // Auto-resolves from ElementTag / flags (Frost -> FrostCrystalField, Arcane -> VoidStarSeal, Lightning -> SkyLightningStrike, Fire -> BlazingMagmaPool / Seismic)
	SkyStrike,          // Alias / Solar Meteor Sky Strike (descending flaming meteor + astrolabe reticle)
	GroundSpike,        // Seismic earth/magma fissure + erupting stone spikes
	LingeringPool,      // Auto-resolves (bGravityPull -> GravitySingularity, bHealsAllies -> SporeCausticPool, Fire -> BlazingMagmaPool, Frost -> FrostCrystalField)
	GravitySingularity, // Solaris Black Hole: swirling space-vortex ground shader + floating spinning SM_VfxSingularity + inward pull particles + collapse implosion!
	SporeCausticPool,   // Bramble Mushroom Pool: organic bubbling caustic+healing ground shader + elastic sprouting SM_VfxMushroomCluster + rising spore/heal pulses!
	SkyLightningStrike, // Forked plasma ground sigil + crackling pre-strike sky arcs + descending SM_VfxLightningSpear!
	FrostCrystalField,  // 6-fold glacial crystal ground fractures + erupting SM_VfxIceSpikes crown!
	VoidStarSeal,       // Counter-rotating hexagram star/moon seal + descending spinning SM_VfxVoidSpire!
	BlazingMagmaPool    // Flowing molten lava with floating obsidian crust plates + periodic ember bursts!
};

UCLASS()
class DUCK_API ADuckHazardZone : public AActor
{
	GENERATED_BODY()

public:
	ADuckHazardZone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
	TObjectPtr<UStaticMeshComponent> TelegraphDisc;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
	TObjectPtr<UStaticMeshComponent> InnerFillDisc;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
	TObjectPtr<UStaticMeshComponent> PropVfxMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ZoneVisuals, Category = "Hazard")
	float Radius = 260.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Hazard")
	float TelegraphDuration = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Hazard")
	float ActiveDuration = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	float DamageAmount = 32.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	bool bDamagesPlayers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	bool bDamagesEnemies = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	bool bApplyChillSlow = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	bool bKnockbackOnDetonate = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	float KnockbackStrength = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ZoneVisuals, Category = "Hazard|Gravity")
	bool bGravityPull = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard|Gravity")
	float GravityPullStrength = 980.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard|Gravity")
	float TickInterval = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard|Gravity")
	float TickDamageRatio = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard|Gravity")
	float FinalImplosionDamage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ZoneVisuals, Category = "Hazard|Support")
	bool bHealsAllies = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard|Support")
	float AllyHealPerTick = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard|Support")
	float AllyShieldPerTick = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ZoneVisuals, Category = "Hazard")
	EDuckHazardVisualStyle VisualStyle = EDuckHazardVisualStyle::Standard;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ZoneVisuals, Category = "Hazard")
	FLinearColor ZoneColor = FLinearColor(1.0f, 0.35f, 0.08f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ZoneVisuals, Category = "Hazard")
	FGameplayTag ElementTag;

	/** Resolves legacy Standard/LingeringPool styles into one of the 8 bespoke visual themes. */
	UFUNCTION(BlueprintCallable, Category = "Hazard")
	EDuckHazardVisualStyle ResolveEffectiveVisualStyle() const;

	bool IsInPostDetonationClimax() const { return bInClimax; }

	/** Played where the zone goes off. Silent when not set. */
	FName BlastSound;
	float BlastVolume = 1.f;
	float BlastPitch = 1.f;

	void ConfigureHazard(
		AActor* InInstigator,
		float InRadius,
		float InTelegraphDuration,
		float InActiveDuration,
		float InDamage,
		bool bInDamagesPlayers,
		bool bInDamagesEnemies,
		FLinearColor InColor,
		FGameplayTag InElementTag,
		bool bInChill = false);

	void ConfigureBossStyle(
		EDuckHazardVisualStyle InVisualStyle,
		bool bInKnockbackOnDetonate = false,
		float InKnockbackStrength = 0.f);

	static constexpr int32 MaxActiveFriendlyTrails = 12;
	static int32 CountActiveFriendlyTrails(UWorld* World);
	bool IsFriendlyElementalTrail() const { return bElementalTrail; }

	void ConfigureElementalTrail(
		AActor* InInstigator,
		float InRadius,
		float InActiveDuration,
		float InDamage,
		FLinearColor InColor,
		FGameplayTag InElementTag,
		uint8 InElementFlags,
		float InChillDuration,
		float InReactionBonus);

	void ConfigureGravityWell(
		AActor* InInstigator,
		float InRadius,
		float InTelegraphDuration,
		float InActiveDuration,
		float InPulseDamage,
		float InFinalImplosionDamage,
		float InPullStrength,
		float InPulseInterval,
		FLinearColor InColor);

	void ConfigureHealingToxicPool(
		AActor* InInstigator,
		float InRadius,
		float InTelegraphDuration,
		float InActiveDuration,
		float InEnemyDamagePerTick,
		float InAllyHealPerTick,
		float InAllyShieldPerTick,
		FLinearColor InColor);

protected:
	// Clients need the visual choice, not the server's damage rules.
	UPROPERTY(ReplicatedUsing = OnRep_ZoneVisuals, BlueprintReadOnly, Category = "Hazard")
	bool bFriendlyFrost = false;

	UPROPERTY(ReplicatedUsing = OnRep_ZoneVisuals, BlueprintReadOnly, Category = "Hazard")
	bool bElementalTrail = false;

	uint8 TrailElementFlags = DuckSynergyElement::None;
	float TrailChillDuration = 0.f;
	float TrailReactionBonus = 0.f;

	UFUNCTION()
	void OnRep_ZoneVisuals();

	void RefreshZoneVisuals();
	void SetupPropVfxForStyle(EDuckHazardVisualStyle EffectiveStyle);
	void UpdateAnimatedVisuals(float DeltaTime, EDuckHazardVisualStyle EffectiveStyle, float TelegraphAlpha);
	void UpdatePropMaterialParams(float FillProgress, float FadeAlpha, float EmissiveBoost);

	static constexpr float ClimaxVisualDuration = 0.48f;

	float Elapsed = 0.f;
	float TickDamageTimer = 0.f;
	float GravityPullTimer = 0.f;
	float PoolPulseTimer = 0.f;
	float ClimaxElapsed = 0.f;
	float PropSpinYaw = 0.f;
	float PropBaseYaw = 0.f;
	float PropTumblePitch = 0.f;
	bool bHasDetonated = false;
	bool bFinalImplosionDone = false;
	bool bInClimax = false;
	bool bLightningPreview1Fired = false;
	bool bLightningPreview2Fired = false;
	bool bUsingCustomGroundMat = false;
	FLinearColor SecondaryZoneColor = FLinearColor::White;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> OuterMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> InnerMID;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PropMIDs;

	void TriggerImpactDamage(float Amount, bool bInitialDetonation = false);
	void PullEnemiesInward();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastDetonateVfx(FName Sound, float Volume, float Pitch);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFinalImplosionVfx();
};
