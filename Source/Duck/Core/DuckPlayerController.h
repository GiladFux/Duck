#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.h"
#include "Haven/DuckHaven.h"
#include "UI/DuckSandboxCatalog.h"
#include "DuckPlayerController.generated.h"

class ACameraActor;
class ADuckLootChest;
class UPointLightComponent;
class UInputMappingContext;
class UInputAction;
class UDuckRelicData;
class UDuckItemData;

UENUM(BlueprintType)
enum class EDuckBindableAction : uint8
{
	MoveForward,
	MoveBackward,
	MoveLeft,
	MoveRight,
	Jump,
	Sprint,
	Dash,
	Primary,
	Secondary,
	Special,
	ActiveItem,
	Interact,
	Inventory,
	ClassMenu,
	Signature,
	MAX UMETA(Hidden)
};

/** Text fields drawn by the HUD and typed into through ADuckPlayerController::InputKey. */
enum class EDuckTextField : uint8
{
	None,
	PlayerName,
	JoinAddress
};

UCLASS()
class DUCK_API ADuckPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADuckPlayerController();

	// Local controls only. Sandbox has no network RPC for granting items.
	bool IsSandbox() const;
	bool bSandboxPanelOpen = false;
	bool bSandboxImmortal = true;
	int32 SandboxTab = 0;
	FString SandboxFeedback;
	DuckSandbox::FFilter SandboxFilters[2];
	bool bSandboxSearching = false;
	bool bSandboxLeftCtrlDown = false;
	bool bSandboxRightCtrlDown = false;
	bool bSandboxLeftAltDown = false;
	bool bSandboxRightAltDown = false;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	/** The Duck Haven screen on display: the fountain or the altar */
	TOptional<EDuckHavenStation> HavenPanel;

	/** Any screen that takes the mouse away from the hero */
	bool IsPanelOpen() const { return bSandboxPanelOpen || HavenPanel.IsSet(); }

	UFUNCTION(Client, Reliable)
	void ClientOpenHavenPanel(EDuckHavenStation Station);
	void CloseHavenPanel();

	void EmbarkSandbox();
	void ToggleSandboxPanel();
	void AdjustSandboxRelic(UDuckRelicData* Relic, int32 Delta);
	void EquipSandboxItem(UDuckItemData* Item);
	void ClearSandboxRelics();
	void ResetSandboxCombat();
	void SpawnSandboxPack();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupInputComponent() override;

	/** True while Tab is held */
	UPROPERTY(BlueprintReadOnly, Category = "UI")
	bool bShowInventoryOverlay = false;

	UPROPERTY(BlueprintReadOnly, Category = "UI")
	bool bShowClassSelectOverlay = false;

	/** Active full-screen menu state (MainMenu, CharacterSelect, Options, or None during gameplay) */
	UPROPERTY(BlueprintReadOnly, Category = "UI|Menu")
	EDuckMenuScreen ActiveMenuScreen = EDuckMenuScreen::MainMenu;

	/** Screen to return to when closing Options (MainMenu or None for gameplay) */
	UPROPERTY(BlueprintReadOnly, Category = "UI|Menu")
	EDuckMenuScreen OptionsReturnScreen = EDuckMenuScreen::None;

	UPROPERTY(BlueprintReadOnly, Category = "UI|Menu")
	int32 SelectedMenuClassIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "UI|Menu")
	int32 HoveredMainMenuIndex = 0;

	// --- Live Player Options ---
	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	float OptionMouseSensitivity = 0.65f;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	float OptionFieldOfView = 90.f;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	float OptionMasterVolume = 1.0f;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	float OptionMusicVolume = 0.85f;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	float OptionSfxVolume = 1.0f;

	/** 0 = General & Audio, 1 = Controls & Keybinds */
	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	int32 ActiveOptionsTab = 0;

	UPROPERTY(BlueprintReadOnly, Category = "UI|Options")
	bool bAwaitingRebind = false;

	UPROPERTY(BlueprintReadOnly, Category = "UI|Options")
	EDuckBindableAction PendingRebindAction = EDuckBindableAction::Jump;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	bool OptionShowDamageNumbers = true;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	bool OptionCameraShake = true;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	bool OptionMotionBlur = false;

	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	bool OptionInvertLook = false;

	// --- Multiplayer. The HUD draws from these and calls them; the controller owns every rule. ---
	/** Host/join screen, reached from CO-OP on the title screen. Starts a LAN search. */
	void OpenMultiplayer();
	void HostGame();
	void JoinFoundGame(int32 Index);
	void JoinTypedAddress();
	/** Leave the lobby or run. The host closes it for everyone. */
	void LeaveParty();

	/** Connected as host or guest, as opposed to solo. */
	bool IsInParty() const;
	bool IsPartyHost() const;
	/** The party is in the champion lobby rather than a run. */
	bool IsInLobby() const;
	/** Joined mid-run and choosing a champion before spawning. */
	bool IsChoosingChampion() const;
	bool IsLocalReady() const;
	void ToggleReady();
	/** Host only: everyone else is ready. */
	bool CanStartRun() const;
	/** What the main lobby button does now: host starts, guest toggles ready, late joiner enters the run, solo embarks. */
	void ConfirmChampion();

	/** Focused row on the host/join screen: 0 host, 1 name, 2 address, 3 join address, 4 refresh, 5 back, 6+ found games. */
	int32 FocusedMultiplayerRow = 0;
	static constexpr int32 FirstFoundGameRow = 6;
	void ActivateMultiplayerRow(int32 Row);

	EDuckTextField ActiveTextField = EDuckTextField::None;
	/** Text being edited, or the stored value when the field is idle. */
	FString GetTextField(EDuckTextField Field) const;
	void BeginTextEdit(EDuckTextField Field);
	void EndTextEdit(bool bCommit);

	/** While downed with living teammates the camera follows one of them. Null otherwise. */
	class ADuckPlayerCharacter* GetSpectateTarget() const { return SpectateTarget.Get(); }
	void CycleSpectateTarget(int32 Step);

	/** Options are kept per machine in GameUserSettings.ini */
	void LoadOptions();
	void SaveOptions() const;

	/** 0 = Low ... 3 = Epic, 4 = Cinematic, -1 = custom mix. Resolution scale is left alone. */
	static int32 GetGraphicsQuality();
	static void SetGraphicsQuality(int32 Level);

	// --- Menu Navigation API ---
	UFUNCTION(BlueprintCallable, Category = "UI|Menu")
	void OpenMainMenu();

	UFUNCTION(BlueprintCallable, Category = "UI|Menu")
	void OpenCharacterSelect();

	UFUNCTION(BlueprintCallable, Category = "UI|Menu")
	void OpenOptionsFromMenu(EDuckMenuScreen ReturnTo);

	UFUNCTION(BlueprintCallable, Category = "UI|Menu")
	void CloseMenusToGameplay();

	UFUNCTION(BlueprintCallable, Category = "UI|Menu")
	void PreviewMenuClass(int32 ClassIndex);

	UFUNCTION(BlueprintCallable, Category = "UI|Menu")
	void EmbarkSelectedClass();

	UFUNCTION(BlueprintCallable, Category = "UI|Menu")
	void QuitToDesktop();

	void ApplyMasterVolumeOption();
	void ApplyAudioOptions();
	static float GetGlobalSfxVolume();

	bool CanSoloPause() const;
	bool IsSoloPaused() const;

	FKey GetBoundKey(EDuckBindableAction Action) const;
	FString GetBoundKeyLabel(EDuckBindableAction Action) const;
	static FString GetBindableActionDisplayName(EDuckBindableAction Action);
	static FString GetGamepadBindLabel(EDuckBindableAction Action);

	void BeginRebind(EDuckBindableAction Action);
	void CancelRebind();
	void ResetKeybindsToDefault();
	void RebuildInputMappings();

	UFUNCTION(Server, Reliable)
	void ServerInteract();

	UFUNCTION(Server, Reliable)
	void ServerStackRelic(ADuckLootChest* Chest, FName RelicId, int32 ExpectedStacks, int32 ExpectedCost);

	UFUNCTION(Server, Reliable)
	void ServerSelectClassByIndex(int32 ClassIndex);

	UFUNCTION(Server, Reliable)
	void ServerStartSinglePlayerRun(int32 ClassIndex);

	UFUNCTION(Server, Reliable)
	void ServerReturnToMainMenu();

	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bNewReady);

	UFUNCTION(Server, Reliable)
	void ServerConfirmLateJoin();

	UFUNCTION(Server, Reliable)
	void ServerWatch(class ADuckPlayerCharacter* Hero);

	/** The engine destroys the pawn here, before GameMode::Logout. */
	virtual void PawnLeavingGame() override;

	/** Typed characters from the viewport, so every keyboard layout works. */
	bool HandleTextFieldChar(TCHAR Typed);

	virtual void ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason) override;

	UFUNCTION(Client, Reliable)
	void ClientCloseMenusToGameplay();

	UFUNCTION(Client, Reliable)
	void ClientOpenMainMenu();

	UFUNCTION(Server, Reliable)
	void ServerUseActiveItem();

	UFUNCTION(Server, Reliable)
	void ServerWarpToBossDebug();

	UFUNCTION(Server, Reliable)
	void ServerRestartRun();

	UFUNCTION(Server, Reliable)
	void ServerGrantTestLootDebug();

	UFUNCTION(Client, Reliable)
	void ClientNotifyRelicAcquired(UDuckRelicData* Relic, int32 NewStackCount);

	UFUNCTION(Client, Reliable)
	void ClientNotifyItemAcquired(UDuckItemData* Item);

	/** Quiet cue when [Q] did nothing (on cooldown, or the item would have no effect) */
	UFUNCTION(Client, Unreliable)
	void ClientNotifyItemRefused();

protected:
	/** Server check: solo player or party host. */
	bool MayCommandRun() const;
	void HandleMultiplayerNavigation();
	bool HandleTextFieldKey(const FInputKeyEventArgs& Params);
	void TickParty();
	double NextGameSearch = 0.;
	bool bSpectating = false;
	FString TextEditBuffer;
	FString TypedJoinAddress;
	TWeakObjectPtr<class ADuckPlayerCharacter> SpectateTarget;

	UPROPERTY() TObjectPtr<ACameraActor> MenuCameraActor;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> ShowcaseFill;
	TWeakObjectPtr<UPrimitiveComponent> ShowcaseHiddenFlowers;
	void LeaveShowcase();
	TArray<TWeakObjectPtr<UPrimitiveComponent>> MenuHiddenBeams;
	bool bMenuCamInitialized = false;
	float MenuCamElapsed = 0.f;
	FName ShowcaseClassId;
	float ShowcaseTime = 0.f;

	/** The key that opened a Haven screen must not close it in the same frame */
	uint64 HavenPanelFrame = 0;

	/** The click that closed a menu must not also attack */
	bool bIgnorePrimaryUntilReleased = false;

	/** True when this controller initiated a single-player Options pause */
	bool bSoloPauseActive = false;

	/** Frame counter when BeginRebind() was invoked, preventing same-frame capture */
	uint64 RebindStartFrame = 0;

	/** Rebindable keyboard/mouse mappings (persisted under [Duck.Keybinds] in GameUserSettings.ini) */
	TMap<EDuckBindableAction, FKey> CustomKeybinds;

	UPROPERTY() TObjectPtr<UInputMappingContext> DefaultIMC;
	UPROPERTY() TObjectPtr<UInputAction> IA_Move;
	UPROPERTY() TObjectPtr<UInputAction> IA_Look;
	UPROPERTY() TObjectPtr<UInputAction> IA_Jump;
	UPROPERTY() TObjectPtr<UInputAction> IA_Sprint;
	UPROPERTY() TObjectPtr<UInputAction> IA_Primary;
	UPROPERTY() TObjectPtr<UInputAction> IA_Secondary;
	UPROPERTY() TObjectPtr<UInputAction> IA_Utility;
	UPROPERTY() TObjectPtr<UInputAction> IA_Special;
	UPROPERTY() TObjectPtr<UInputAction> IA_Signature;
	UPROPERTY() TObjectPtr<UInputAction> IA_Interact;
	UPROPERTY() TObjectPtr<UInputAction> IA_ActiveItem;
	UPROPERTY() TObjectPtr<UInputAction> IA_HoldInventory;
	UPROPERTY() TObjectPtr<UInputAction> IA_ToggleClassMenu;
	UPROPERTY() TObjectPtr<UInputAction> IA_Slot1;
	UPROPERTY() TObjectPtr<UInputAction> IA_Slot2;
	UPROPERTY() TObjectPtr<UInputAction> IA_Slot3;
	UPROPERTY() TObjectPtr<UInputAction> IA_Slot4;
	UPROPERTY() TObjectPtr<UInputAction> IA_Slot5;
	UPROPERTY() TObjectPtr<UInputAction> IA_DebugBoss;
	UPROPERTY() TObjectPtr<UInputAction> IA_DebugRestart;
	UPROPERTY() TObjectPtr<UInputAction> IA_DebugLoot;

	void InitDefaultKeybinds();
	bool HandleKeyRebindCapture();
	void ClearSoloPause();

	void BuildDefaultEnhancedInput();
	void ApplyMenuInputMode(bool bMenuActive);
	void EnsureMenuCamera();
	void UpdateMenuCamera(float DeltaTime);
	void HandleMenuKeyboardNavigation();

	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleJump();
	void HandleJumpReleased();
	void HandleSprintToggle();
	void HandleAbilityPressed(FGameplayTag InputTag);
	void HandleAbilityReleased(FGameplayTag InputTag);
	void HandleInteract();
	void HandleActiveItem();
	void HandleInventoryPressed();
	void HandleInventoryReleased();
	void SetInventoryOverlay(bool bShow);
	void HandleToggleClassMenu();
	void HandleSlotSelect(int32 SlotIndex);
	void HandleDebugBoss();
	void HandleDebugRestart();
	void HandleDebugLoot();
};
