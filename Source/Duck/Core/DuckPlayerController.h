#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.h"
#include "Core/DuckAchievements.h"
#include "Haven/DuckHaven.h"
#include "UI/DuckSandboxCatalog.h"
#include "DuckPlayerController.generated.h"

class ACameraActor;
enum class EDuckEmote : uint8;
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
	Ping,
	Emote,
	MAX UMETA(Hidden)
};

/** Text fields drawn by the HUD and typed into through ADuckPlayerController::InputKey. */
enum class EDuckTextField : uint8
{
	None,
	PlayerName,
	JoinAddress
};

enum class EDuckSummaryAction : uint8
{
	RiseAgain,
	MainMenu,
	Close,
	LeaveParty
};

class ADuckBossFilm;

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
	/** 0 relics, 1 gear, 2 levels. Only the first two have a filter. */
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

	/** True while Alt is held: tooltips add current damage and proc coefficients. */
	bool WantsDetails() const;

	/** Any screen that takes the controls away from the hero */
	bool IsPanelOpen() const;

	/** The film of entering a realm */
	const class ADuckArrival* GetArrival() const { return Arrival; }
	/** It is about to start, as soon as the map is up. Until then the screen stays inside the rift. */
	bool IsArrivalDue() const;

	/** The film in which the last boss comes down from his throne */
	const class ADuckBossFilm* GetBossFilm() const { return BossFilm; }
	/** This player skipped it, and the others are still watching */
	bool IsWaitingForBossFilm() const;

	/** The film after the last boss, and the win screen that follows it */
	const class ADuckEnding* GetEnding() const { return Ending; }
	bool IsWinScreenOpen() const { return bWinScreen; }
	float GetEndingRunTime() const { return EndingRunTime; }
	void SkipEnding();
	void CloseWinScreen();

	UFUNCTION(Client, Reliable)
	void ClientOpenHavenPanel(EDuckHavenStation Station);
	void CloseHavenPanel();

	// --- Pings and emotes ---
	/** Held open with the emote key. Drawn by the HUD. */
	bool IsEmoteWheelOpen() const { return bEmoteHeld && EmoteHeldFor() >= EmoteTapSeconds; }
	/** The emote the mouse or stick points at. MAX in the middle. */
	EDuckEmote GetWheelEmote() const;
	/** Where the pointer is inside the wheel, 1 at its rim. Right and down are positive. */
	FVector2D GetWheelAim() const { return WheelAim / WheelReach; }

	void EmbarkSandbox();
	/** Test run on the maps drawn by hand instead of made-up ones. Solo player or host. */
	void EmbarkOldMaps();
	void ToggleSandboxPanel();
	void AdjustSandboxRelic(UDuckRelicData* Relic, int32 Delta);
	void EquipSandboxItem(UDuckItemData* Item);
	void ClearSandboxRelics();
	void ResetSandboxCombat();
	void GoToSandboxStage(int32 Stage);
	void FightSandboxBoss();
	void SpawnSandboxPack();
	/** One after another, each press brings the next kind. */
	void SpawnSandboxMiniboss();
	int32 NextSandboxMiniboss = 0;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupInputComponent() override;
	virtual void UpdateRotation(float DeltaTime) override;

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

	/** The last difficulty this player chose for their own runs. ADuckGameState::Difficulty is the one in force. */
	UPROPERTY(BlueprintReadWrite, Category = "UI|Options")
	EDuckDifficulty OptionDifficulty = EDuckDifficulty::Normal;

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
	/** Solo player or host, before a run. The server asks the same. */
	bool MayChooseDifficulty() const;
	/** Sets it for the coming run and remembers it. Does nothing when this player may not choose. */
	void ChooseDifficulty(EDuckDifficulty NewDifficulty);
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

	// --- Run summary (DuckRunSummary.cpp). The screen opens and closes by itself with the state of the run. ---
	/** Buttons on the summary, left to right. The host of a party decides, guests may look away or leave. */
	static TArray<EDuckSummaryAction> GetSummaryActions(bool bVictory, bool bParty, bool bHost);
	void ActivateSummaryAction(EDuckSummaryAction Action);
	int32 SummaryFocus = 0;
	double SummaryOpenedAt = 0.;

	/** Options are kept per machine in GameUserSettings.ini */
	void LoadOptions();
	void SaveOptions() const;

	/** 0 = Low ... 3 = Epic, 4 = Cinematic, -1 = custom mix. Resolution scale is left alone. */
	static int32 GetGraphicsQuality();
	static void SetGraphicsQuality(int32 Level);
	/** Share of the window's resolution the 3D world is drawn at, in percent. 0 lets the engine choose. */
	static float GetRenderResolution();
	static void SetRenderResolution(float Percent);
	/** Low uses a cheaper method. Call after the quality level changes. */
	static void ApplyEdgeSmoothing();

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

	// --- Skins and collection ---
	/** Remembers an owned skin for its champion and wears it now when that champion is selected. False when locked. */
	bool EquipSkin(FName SkinId);

	/** Tells the server which owned skin this player wears for their current champion. */
	UFUNCTION(Server, Reliable)
	void ServerSetSkin(FName SkinId);

	/** Achievement progress and new loot for this player's own profile. */
	UFUNCTION(Client, Reliable)
	void ClientReportFeat(const FDuckFeatReport& Report);

	UFUNCTION(Client, Reliable)
	void ClientDiscover(FName Id, bool bRelic);

	/** Champions, relics, equipment and achievements, reached from COLLECTION on the title screen. */
	void OpenCollection();
	/** Developer view of the collection with everything unlocked */
	void ToggleShowAll();
	/** 0 champions, 1 relics, 2 equipment, 3 achievements */
	int32 CollectionTab = 0;
	/** Focused entry in the open tab. The champions tab counts skins in DuckSkins::GetAll order. */
	int32 CollectionIndex = 0;
	/** Skin row focus on the champion screen; may rest on a locked skin to read how to earn it. None = the equipped one. */
	FName FocusedSkinId;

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
	void ServerStartSinglePlayerRun(int32 ClassIndex, bool bOldMaps = false);

	UFUNCTION(Server, Reliable)
	void ServerSetDifficulty(EDuckDifficulty NewDifficulty);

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
	/** Puts the remembered difficulty in force when this player hosts or plays alone. */
	void ApplySavedDifficulty();
	void HandleMultiplayerNavigation();
	void HandleCollectionNavigation();
	bool HandleTextFieldKey(const FInputKeyEventArgs& Params);
	void TickParty();
	void TickRunSummary();
	void HandleSummaryNavigation();
	bool IsSummaryCurrent() const;
	void CloseRunSummary();
	int32 SummaryClosed = 0;	// Serial of the last summary this player put away
	double WipeSeenAt = 0.;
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

	UPROPERTY(Transient) TObjectPtr<ADuckEnding> Ending;
	bool bWinScreen = false;
	/** The ending that was already played or skipped, by its start time */
	float SeenEnding = 0.f;
	bool bRaceLeaveArmed = false;
	float EndingRunTime = 0.f;
	void TickEnding(float DeltaTime);

	UPROPERTY(Transient) TObjectPtr<ADuckBossFilm> BossFilm;
	float SeenBossFilm = 0.f;
	void TickBossFilm(float DeltaTime);
	UFUNCTION(Server, Reliable)
	void ServerBossFilmDone();

	UPROPERTY(Transient) TObjectPtr<ADuckArrival> Arrival;
	/** The last arrival and departure that were shown, by their server time */
	float SeenArrival = 0.f;
	int32 ReportedLand = 0;
	/** Guest: the land this computer has built, for the host's log */
	UFUNCTION(Server, Reliable)
	void ServerReportLand(int32 Seed, const TArray<float>& Heights);
	float SeenLeave = 0.f;
	void TickArrival();
	void DropArrival();
	/** Holding the interact key leaves the Duck Haven race */
	void TickRaceLeave(float DeltaTime);
	/** Ends the film without touching any menu */
	void DropEnding();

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
	/** Tells the movement which skill buttons are down: they hold the hook, the dive and the punch. */
	void SetMoveHeld(const FGameplayTag& InputTag, bool bHeld);
	/** Lets go of everything, for when a menu takes the keys. */
	void ReleaseHeldInputs();
	void HandleInteract();

	// --- Pings and emotes ---
	static constexpr double EmoteTapSeconds = 0.18;
	static constexpr double WheelReach = 7.;	// In mouse look units
	UPROPERTY() TObjectPtr<UInputAction> IA_Ping;
	UPROPERTY() TObjectPtr<UInputAction> IA_Emote;
	bool bEmoteHeld = false;
	double EmoteHeldSince = 0.;
	FVector2D WheelAim = FVector2D::ZeroVector;
	/** A menu, panel or overlay is up */
	bool IsCommsBlocked() const { return IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None || bShowInventoryOverlay || bShowClassSelectOverlay; }
	double EmoteHeldFor() const { return FPlatformTime::Seconds() - EmoteHeldSince; }
	void HandlePing();
	void HandleEmotePressed();
	void HandleEmoteReleased();
	void HandleEmoteCanceled() { bEmoteHeld = false; }
	void TickEmoteWheel();
	/** Keys added in an update must not land on one the player already uses. */
	void SettleNewKeybinds(const TArray<EDuckBindableAction>& Unsaved);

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
