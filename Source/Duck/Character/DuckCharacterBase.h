#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Combat/DuckVfxBurst.h"
#include "DuckCharacterBase.generated.h"

class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class UDuckCombatJuiceComponent;
enum class EDuckEmote : uint8;

UENUM(BlueprintType)
enum class EDuckAnimAction : uint8
{
	None,
	MeleeSwing1,
	MeleeSwing2,
	MeleeSwing3,
	RangedShot,
	DashRoll,
	AbilityCast,
	LeapSlamAir,
	ItemReceive,
	EnemyTelegraph,
	HitStagger,
	DeathFall,
	EnemyRecover,
	EnemyThrowWindup,	// Rears up with a boulder or a mouthful of magma
	EnemyThrowRelease,
	HeroRoll			// Somersault along the dash
};

UENUM(BlueprintType)
enum class EDuckLocomotionGait : uint8
{
	HeroBiped,        // Articulated 2-foot stride + wing pump + footstep dust puffs + hip weight shift!
	PredatorStalk,    // Rift Stalker: hunched low hunting gallop + counter-slashing scythe-claws!
	SeraphHover,      // Jade Seraph: sinuous floating glide + rhythmic spirit-wing beats!
	BehemothStomp,    // Obsidian Behemoth: heavy stomping trudge + ground dust + grinding bronze wheel-halo!
	OracleLevitate,   // Void Oracle: regal eerie levitation + dual tilted gyroscopic runic rings!
	WraithFloat,      // Ashen Wraith: swaying levitation + pendulum swinging chain-lanterns!
	SentinelMarch,    // Stone Sentinel: heavy rhythmic stone stomp + orbiting floating jade shields!
	TenguSkim,        // Storm Tengu: low banking predatory glide + fast rhythmic thunder-wing beats!
	JackalBound,
	MothFlutter,
	BeetleCrawl,
	BellSway,
	BallRoll
};

UCLASS(Abstract)
class DUCK_API ADuckCharacterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ADuckCharacterBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual UDuckAbilitySystemComponent* GetDuckASC() const { return nullptr; }
	virtual UDuckAttributeSet* GetDuckAttributeSet() const { return nullptr; }

	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Duck|Character")
	virtual bool IsDead() const;

	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	void SetStylizedColors(FLinearColor PrimaryColor, FLinearColor AccentColor);

	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	virtual void PlayHitFlash(FLinearColor FlashColor = FLinearColor(1.0f, 0.78f, 0.32f, 1.f));

	/** A glowing layer over the whole body and the weapon. 0 turns it off. Local and cosmetic. */
	void SetShine(float Strength, const FLinearColor& Color);

	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	void PlayAttackPulse(FLinearColor PulseColor);

	void PlayAttackPulseWithSound(FLinearColor PulseColor, const TCHAR* SoundPath, float Volume, float PitchJitter);
	void PlaySpellImpact(const FVector& Location, bool bBurst);

	/**
	 * Swaps primitive placeholder meshes for an imported stylized Blender mesh.
	 * Hides WeaponMesh by default to prevent stray floating artifacts on enemies/bosses.
	 */
	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	bool TryApplyCustomMesh(const FString& MeshAssetPath, float UniformScale = 1.0f);

	/**
	 * Attaches a sculpted 3D weapon mesh to WeaponPivot preserving all imported multi-material slots.
	 * Hides WeaponMesh gracefully if the asset is not found yet.
	 */
	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	bool SetCustomWeaponMesh(const FString& MeshPath, FVector InPivotOffset, FRotator RestRot, float Scale);

	/** Marks the held weapon as a gun: shots spawn from this mesh-space point and the gun pitches with the aim. */
	void SetWeaponMuzzle(const FVector& InMuzzleOffset);

	/** World-space muzzle of the held gun in its steady aim pose (ignores body animation). Returns false when the held weapon is not a gun. */
	bool GetWeaponMuzzleLocation(FVector& OutLocation) const;

	/**
	 * Attaches an articulated limb/wing/claw/halo/ring mesh to StylizedRigRoot, preserving all imported
	 * multi-material slots and collecting dynamic MIDs so HitFlash syncs with the body.
	 */
	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	bool SetArticulatedPartMesh(UStaticMeshComponent* PartComp, const FString& MeshPath, FVector InOffset, FRotator InRestRot, float InScale = 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Duck|Anim")
	EDuckLocomotionGait LocomotionGait = EDuckLocomotionGait::HeroBiped;

	UFUNCTION(BlueprintCallable, Category = "Duck|Juice")
	UDuckCombatJuiceComponent* GetCombatJuice() const { return CombatJuice; }

	UFUNCTION(BlueprintCallable, Category = "Duck|Anim")
	void TriggerLandingDip();

	// Local menu pose only. A zero class ID releases the rig back to locomotion.
	void SetShowcasePose(FName ClassId, float Progress)
	{
		ShowcaseClass = ClassId;
		ShowcaseProgress = Progress;
	}

	/** A short gesture on top of the walk. Local and cosmetic: any attack, hit or dash ends it. */
	void PlayEmote(EDuckEmote Emote);
	bool IsEmoting() const { return EmoteTime >= 0.f; }

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayAnimAction(EDuckAnimAction Action, float Duration, FLinearColor AccentColor = FLinearColor::White);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayItemReceive(FVector PickupOrigin, FLinearColor RarityColor);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnVfx(FVector Location, FLinearColor Color, float StartRadius, float EndRadius, float Duration, EDuckVfxShape Shape);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnThemedWarning(FVector Location, FLinearColor Color, float Radius, float Duration, EDuckVfxGroundTheme Theme, bool bFollow = false);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnSlashArc(FVector Location, FRotator Orientation, FLinearColor Color, float Radius, float Duration, bool bReverseSweep);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnNiagara(FVector Location, FRotator Rotation, FName SystemAssetPath, float Scale = 1.0f);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnColoredNiagara(FVector Location, FRotator Rotation, FName SystemAssetPath, float Scale, FLinearColor Color);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastWorldSfx(FName SoundPath, FVector Location, float Volume, float Pitch);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastMuzzleFlash(FVector Location, FRotator Rotation, FLinearColor Color, float Scale);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnBeam(FVector Start, FVector End, FLinearColor Color, float Thickness, float Duration);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnLightningArc(FVector Start, FVector End, FLinearColor Color, float Thickness, float Duration);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastDamageNumber(FVector WorldLoc, float Damage, bool bIsCrit, bool bIsHeal);

	/** The sculpted body on show, headgear included */
	const class UStaticMesh* GetSculptedMesh() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<USceneComponent> StylizedRigRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<USceneComponent> WeaponPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> VisorMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> CustomStylizedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> AnimPartL1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> AnimPartR1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> AnimPartL2;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> AnimPartR2;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Juice")
	TObjectPtr<UDuckCombatJuiceComponent> CombatJuice;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BodyMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> AccentMID;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CustomMeshMIDs;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ShineMID;
	bool bShining = false;

	FLinearColor StoredPrimaryColor = FLinearColor(0.2f, 0.72f, 1.f, 1.f);
	FLinearColor StoredAccentColor = FLinearColor(1.f, 0.8f, 0.2f, 1.f);
	float HitFlashTimer = 0.f;
	static constexpr float HitFlashDuration = 0.09f;
	float AttackPulseTimer = 0.f;
	UPROPERTY(Transient)
	double NextSpellImpactSoundTime = 0.0;
	float WalkBobPhase = 0.f;
	float IdleBreathPhase = 0.f;
	float GaitAnimTime = 0.f;
	float WingBeatPhase = 0.f;
	FName ShowcaseClass;
	float ShowcaseProgress = 0.f;
	float HaloSpinAngle = 0.f;
	float OracleOuterYaw = 0.f;
	float ShellOpen = 0.f;		// Mirrorback Beetle: 1 while its wing cases are up and the mirror is down
	float OracleOuterRoll = 0.f;
	float OracleInnerYaw = 0.f;
	float OracleInnerRoll = 0.f;
	float SmoothedMoveAlpha = 0.f;
	int32 LastFootstepHalfCycle = 0;
	float LandingDipTimer = 0.f;
	float SmoothedForwardLean = 0.f;
	float SmoothedBankRoll = 0.f;
	float PrevActorYaw = 0.f;
	bool bPrevYawInitialized = false;

	FVector PartL1Offset = FVector::ZeroVector;
	FRotator PartL1RestRot = FRotator::ZeroRotator;
	float PartL1BaseScale = 1.f;
	bool bHasPartL1 = false;

	FVector PartR1Offset = FVector::ZeroVector;
	FRotator PartR1RestRot = FRotator::ZeroRotator;
	float PartR1BaseScale = 1.f;
	bool bHasPartR1 = false;

	FVector PartL2Offset = FVector::ZeroVector;
	FRotator PartL2RestRot = FRotator::ZeroRotator;
	float PartL2BaseScale = 1.f;
	bool bHasPartL2 = false;

	FVector PartR2Offset = FVector::ZeroVector;
	FRotator PartR2RestRot = FRotator::ZeroRotator;
	float PartR2BaseScale = 1.f;
	bool bHasPartR2 = false;

	FVector WeaponBasePivotOffset = FVector(18.f, 44.f, 56.f);
	FRotator WeaponBaseRestRot = FRotator::ZeroRotator;
	bool bHasCustomWeapon = false;

	FVector WeaponMuzzleOffset = FVector::ZeroVector;
	bool bHasWeaponMuzzle = false;
	/** 0 = gun follows the body animation, 1 = gun points where the player aims */
	float GunAimAlpha = 0.f;

	EDuckAnimAction ActiveAnimAction = EDuckAnimAction::None;
	float AnimElapsed = 0.f;
	float AnimDuration = 0.f;
	FLinearColor AnimAccentColor = FLinearColor::White;
	bool bTriggeredActionImpact = false;

	uint8 EmotePose = 0;
	float EmoteTime = -1.f;
	static constexpr float EmoteDuration = 1.9f;
	// A champion's body and weapon, for heroes and the rival duck. Defined with the hero's part table in DuckPlayerCharacter.cpp.
	void DressAsHero(const class UDuckCharacterClassData* ClassData, const struct FDuckSkinDef* Skin);
	void HoldWeapon(const class UDuckItemData* Weapon, const UDuckCharacterClassData* ClassData);
	void PaintWeapon(const FDuckSkinDef* Skin);
	virtual bool HasHeroRig() const { return false; }
	/** Repaints for one skin by weapon slot. Null = that slot keeps its own material. */
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UMaterialInterface>> WeaponPaint;
	FName WeaponPaintSkin;

	void PlayLocalAnimAction(EDuckAnimAction Action, float Duration, FLinearColor AccentColor);
	void RebuildCustomMeshMIDs();
	void ClearArticulatedParts();
	virtual bool IsGaitSurging() const { return ActiveAnimAction == EDuckAnimAction::EnemyTelegraph; }
	virtual float GetExtraForwardLeanDegrees() const { return 0.f; }
	/** Lets a special move pose the body before combat animations are added. */
	virtual void AddMovePose(float DeltaTime, FVector& RigLoc, FRotator& RigRot, FVector& WepLoc, FRotator& WepRot, FRotator& LeftWing, FRotator& RightWing) {}
	/** Turns the body around a point above the feet instead of around the feet. */
	static void TurnRigAround(const FQuat& Turn, const FVector& Center, FVector& RigLoc, FRotator& RigRot);
	virtual void GetAdditionalRigAnimOffset(float DeltaTime, FVector& OutLocOffset, FRotator& OutRotOffset) const {}
	virtual void ApplyEffectiveMoveSpeed(float BaseMoveSpeed);

	void BuildStylizedMaterials();
	void BindMoveSpeedAttribute(UDuckAbilitySystemComponent* ASC);
};
