#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Fonts/SlateFontInfo.h"
#include "Haven/DuckHavenComponent.h"
#include "DuckTypes.h"
#include "Core/DuckSessionSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "DuckHUD.generated.h"

class UTexture2D;
class UFont;
class UDuckRelicData;
class UDuckItemData;
class UDuckCharacterClassData;
class UDuckGameplayAbility;
class UDuckAttributeSet;
class UDuckInventoryComponent;
class UDuckRelicComponent;
class ADuckPlayerState;
class ADuckPlayerCharacter;
struct FDuckAchievementDef;
struct FDuckPing;
enum class EDuckEmote : uint8;
struct FDuckSkinDef;

UENUM()
enum class EDuckTextStyle : uint8
{
	BannerDisplay, // 34pt carved
	HeroTitle,     // 28pt carved
	SectionHeader, // 20pt carved: names and headings
	HudNumeric,    // 18pt carved, 2px outline
	BodyReadable,  // 15pt semibold
	BadgeCompact,  // 13pt bold (hard minimum floor: 13pt)
	DamageNormal,  // 22pt carved, 2px outline
	DamageCrit,    // 32pt carved, 3px outline
	MenuText       // 18pt semibold: everything that is not a name
};

enum class EDuckTextAlign : uint8
{
	Left,
	Center,
	Right
};

struct FDuckActiveDamageNumber
{
	FDuckDamageFeedback Data;
	float RemainingTime = 0.85f;
	float TotalLifetime = 0.85f;
	FVector Velocity = FVector(0.f, 0.f, 75.f);
	float Shift = 0.f;	// Sideways on the screen, -1 to 1
};

struct FDuckLootRevealBanner
{
	FString CategoryLabel;
	FString DisplayName;
	FString SummaryLine;
	FLinearColor RarityColor = FLinearColor::White;
	EDuckRarity Rarity = EDuckRarity::Common;
	TWeakObjectPtr<UTexture2D> IconTex;
	FString FallbackGlyph;
	int32 StackOrQty = 1;
	bool bIsRelic = true;
	float Elapsed = 0.f;
	float Duration = 3.20f;
};

/** A HUD icon that shows a description when hovered while Tab is held. Rebuilt every frame. */
struct FDuckHudHoverTarget
{
	FBox2D Rect = FBox2D(ForceInit);
	FString Title;
	FString Subtitle;
	FString Description;
	FLinearColor Color = FLinearColor::White;

	/** What the icon stands for, at most one. Source of the Alt details. */
	const class UDuckGameplayAbility* Ability = nullptr;
	const class UDuckRelicData* Relic = nullptr;
	const class UDuckItemData* Item = nullptr;

	/** Ability dock: width of the key badge on the icon's top border (0 = not in the dock) */
	float KeyBadgeW = 0.f;

	/** Whose stats the Alt details use. Nobody means your own. */
	const class ADuckPlayerState* Holder = nullptr;
};

/** Everything the party screens draw, read once per frame from the controller, session and player states. */
struct FDuckPartyView
{
	bool bInParty = false;
	bool bHost = false;
	bool bInLobby = false;
	bool bChoosingChampion = false;
	bool bReady = false;
	bool bCanStart = false;
	EDuckConnection Connection = EDuckConnection::Offline;
	bool bSearching = false;
	TArray<FDuckFoundGame> Games;
	TArray<FString> InviteAddresses;
	FString NameText;
	FString AddressText;
	FString Target;		// Where a pending join is heading
	FString Notice;
	EDuckTextField ActiveField = EDuckTextField::None;
	TWeakObjectPtr<ADuckPlayerCharacter> SpectateTarget;
	/** Host first, then by player id. Every screen and every player sees the same order. */
	TArray<TWeakObjectPtr<ADuckPlayerState>> Members;
};

UCLASS()
class DUCK_API ADuckHUD : public AHUD
{
	GENERATED_BODY()

public:
	ADuckHUD();

	virtual void DrawHUD() override;

	UFUNCTION(BlueprintCallable, Category = "HUD")
	void AddDamageFeedback(const FDuckDamageFeedback& Feedback);

	void EnqueueRelicReveal(const UDuckRelicData* Relic, int32 NewStackCount);
	void EnqueueItemReveal(const UDuckItemData* Item);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** A remote player's name made safe to draw: one line, at most 16 characters, never empty. */
	static FString CleanPlayerName(const FString& Raw);

	/** What the edge-of-screen marker points at: the boss in a fight, else an open way out of the arena or of Duck Haven.
	 *  Never the rifts of a stage, which the players have to find. */
	static AActor* FindCompassTarget(const UWorld* World);

#if WITH_DEV_AUTOMATION_TESTS
	/** Stand-in connection state for screenshots. Members still come from the game state. */
	TOptional<FDuckPartyView> PartyPreview;
	const FDuckPartyView& GetPartyView() const { return PartyView; }
	FBox2D GetPartyFramesRectForTest() const { return PartyFramesRect; }
	const TArray<FBox2D>& GetMarkerRectsForTest() const { return MarkerRects; }
	/** While set, collects every string drawn, so a test can prove that locked things stay secret. */
	TOptional<TArray<FString>> DrawnTextForTest;
	bool IsToastShownForTest() const { return ToastQueue.Num() > 0; }
	void ClearToastsForTest() { ToastQueue.Reset(); ToastElapsed = 0.f; }
	/** The picker on the champion screen, in pixels. Invalid for a late joiner. */
	FBox2D GetDifficultyRectForTest() const { return DifficultyRect; }
	/** One line on what a difficulty changes, from the balance file. */
	static FString DescribeDifficulty(EDuckDifficulty Difficulty);
	void ArmLeaveForTest(EDuckMenuScreen Screen) { bLeaveArmed = true; LeaveArmedScreen = Screen; }
#endif

protected:
	TArray<FDuckActiveDamageNumber> ActiveDamageNumbers;
	TArray<FDuckLootRevealBanner> LootRevealQueue;
	TArray<FDuckHudHoverTarget> HoverTargets;

	float HitmarkerTimer = 0.f;
	bool bHitmarkerCrit = false;
	float CachedUiScale = 1.0f;
	FVector2D LastMainMenuMouse = FVector2D(-1.f, -1.f);
	bool bFontsInitialized = false;

	/** Open Sans cut into facets like the ducks, by Tools/fonts/build_duck_carved.py */
	UPROPERTY()
	TObjectPtr<UObject> CarvedFace;

	UPROPERTY()
	TObjectPtr<UObject> TextFace;

	UPROPERTY()
	TObjectPtr<UFont> SansFont;

	/** Both faces in one font, put together when the HUD first draws */
	UPROPERTY(Transient)
	TObjectPtr<UFont> Lettering;

	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> CachedTextures;

	// --- Vector FreeType Typography ---
	void EnsureFontsLoaded();
	FSlateFontInfo MakeFontInfo(EDuckTextStyle Style, float SizeOverride = 0.f, float OutlineAlphaScale = 1.f);
	FVector2D MeasureStyledText(const FString& Text, EDuckTextStyle Style, float SizeOverride = 0.f);

	void DrawStyledText(
		const FString& Text,
		FLinearColor Color,
		float X,
		float Y,
		EDuckTextStyle Style,
		EDuckTextAlign Align = EDuckTextAlign::Left,
		float SizeOverride = 0.f,
		float ScaleMultiplier = 1.0f);

	void DrawFittedText(
		const FString& Text,
		FLinearColor Color,
		float X,
		float Y,
		float MaxWidth,
		EDuckTextStyle Style,
		EDuckTextAlign Align = EDuckTextAlign::Left,
		float StartSizeOverride = 0.f,
		float MinPointSize = 13.f);

	/** The white neck ring under a heading */
	void DrawNeckRing(float X, float Y, float W, float H, float Alpha = 1.f);

	// --- Asset & Icon Lookup ---
	UTexture2D* LoadCachedTexture(const FString& AssetPath);
	UTexture2D* GetIconForRelic(const UDuckRelicData* Relic);
	UTexture2D* GetIconForItem(const UDuckItemData* Item);
	UPROPERTY()
	TObjectPtr<UTexture2D> AbilityEmblems;
	bool DrawAbilityEmblem(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor Tint = FLinearColor::White);
	UTexture2D* GetPortraitForClass(const UDuckCharacterClassData* Cls);
	/** The champion's own portrait while a skin has no painting */
	UTexture2D* GetPortraitForSkin(const FDuckSkinDef* Skin);
	/** The skin this player wears */
	UTexture2D* GetPortraitForPlayer(const ADuckPlayerState* Player);
	/** The skin this machine's player picked for a champion */
	UTexture2D* GetEquippedPortrait(const UDuckCharacterClassData* Cls);

	// --- Painted boards ---
	/** Flat paint on a hand-sawn board: its corners sit a little out of true, the same way at every draw.
	 *  Depth shows that much of the board's lower edge. It never leaves the rectangle, so hit areas fit. */
	void DrawBoard(float X, float Y, float W, float H, FLinearColor Paint, float Depth = 0.f);

	/** Board for something to press. Lit is orange and needs Bark lettering, see ButtonInk.
	 *  Focus puts a white rim around it: that is where the mouse or the gamepad is. */
	void DrawButtonBoard(float X, float Y, float W, float H, bool bLit, bool bFocus = false, bool bEnabled = true);
	void DrawFocusRim(float X, float Y, float W, float H);
	/** Goes smoothly toward the target, also while the game is paused. A key that was not drawn for a moment starts at the target. */
	float Ease(uint32 Key, float Target, float Seconds = .12f);
	/** 0 to 1 while something that just came on screen arrives. Call it every frame the thing is drawn. */
	float Arrive(uint32 Key, float Seconds = .24f, float Delay = 0.f);
	struct FUiMotion { float Value = 0.f; double Since = 0., Seen = 0.; uint64 Frame = 0; };
	TMap<uint32, FUiMotion> Motions;
	FUiMotion& TouchMotion(uint32 Key, float Start, float& OutDelta);
	static FLinearColor ButtonInk(bool bLit, bool bEnabled = true);

	/** Window or card painted like a mallard: green head, white neck ring, darker body */
	void DrawMallardBoard(float X, float Y, float W, float H, float HeadH, FLinearColor Head, FLinearColor Body, float Alpha = 1.f);

	/** Solid arrowhead with its tip at the given point */
	void DrawPointer(const FVector2D& Tip, const FVector2D& Direction, float Size, FLinearColor Paint);

	void DrawRelicIconOrEmblem(const UDuckRelicData* Relic, float X, float Y, float Size);
	void DrawItemEmblem(const UDuckItemData* Item, float X, float Y, float Size);
	void DrawAbilityIconTile(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor AccentColor, float CooldownFrac = 0.f);

	void DrawSlot(
		float X,
		float Y,
		float Size,
		FLinearColor RarityCol,
		bool bOccupied,
		UTexture2D* IconTex,
		const FString& FallbackTag = TEXT(""),
		float Alpha = 1.0f);

	void DrawPillBadge(
		float X,
		float Y,
		float W,
		float H,
		const FString& Label,
		FLinearColor Paint,
		FLinearColor TextColor,
		float PointSize = 13.f);

	void DrawProgressBar(
		float X,
		float Y,
		float W,
		float H,
		float Pct,
		FLinearColor FillColor,
		FLinearColor BgColor,
		const FString& RightLabel = TEXT(""),
		int32 Segments = 0);

	/** Combined beveled health + barrier bar shared by local vitals and party frames */
	void DrawVitalsBar(
		float X,
		float Y,
		float W,
		float H,
		float HP,
		float MaxHP,
		float Shield,
		FLinearColor HealthColor,
		bool bLowPulse = false,
		bool bShowTicks = false);

	float GetAbilityDockTopY() const;

	/** Left edge of the ability dock: its [Q] slot */
	float GetAbilityDockLeftX() const;

	/** Scale the combat HUD against both viewport axes, including narrow splits. */
	float GetCombatHudScale() const;
	float GetVitalsRightX() const;
	void DrawCombatLabel(const FString& Text, FLinearColor Tint, float X, float CenterY, float MaxWidth, float PointSize,
		EDuckTextAlign Align = EDuckTextAlign::Left, EDuckTextStyle Style = EDuckTextStyle::MenuText);

	/** Stage, theme and threat card in the top-right corner */
	FBox2D GetStageCardRect() const;

	// --- Battle HUD: shared pieces ---
	/** Once a frame before anything is drawn: key hints, and the boss bar coming and going */
	void TickBattleHud();
	/** Where the bar was before the last hits. Runs down to Share after a moment. */
	float TrailOf(uint32 Key, float Share);
	/** Bar with a trail behind damage. Barrier continues the fill, Alarm (0 to 1) lights the rim, Marks are notches. Shares of the full width. */
	void DrawBattleBar(uint32 Key, float X, float Y, float W, float H, float Share, FLinearColor Color, float Alpha = 1.f,
		float Barrier = 0.f, float Alarm = 0.f, TConstArrayView<float> Marks = {});
	/** Soft shade with an opacity for each corner, clockwise from the top left */
	void DrawShade(float X, float Y, float W, float H, float TL, float TR, float BR, float BL, FLinearColor Ink = FLinearColor(.004f, .004f, .006f));
	/** Shade that fades out on all sides, behind lettering in the middle of the screen */
	void DrawSoftBand(float CX, float Y, float W, float H, float Alpha);
	void DrawGem(float CX, float CY, float R, FLinearColor Paint);
	float KeycapWidth(const FString& Key, float S);
	/** Returns its width */
	float DrawKeycap(const FString& Key, float CX, float CY, float S, float Alpha = 1.f, bool bDim = false);
	/** Name over something in the world, or at the screen's edge */
	void DrawMarkerPill(const FString& Label, FLinearColor Tint, float CX, float CY, float W, float H, float Pt, bool bAlarm = false);
	void DrawCooldownSweep(float X, float Y, float Size, float Share);
	/** Ability tile 0 to 3, or the item at -1 */
	FBox2D DockTile(int32 Slot) const;

	struct FBarTrail { float Value = 0.f; float Last = 0.f; double HitAt = 0., Seen = 0.; };
	TMap<uint32, FBarTrail> BarTrails;
	static constexpr float PartyFrameWidth = 262.f;
	/** The boss bar and the stage banner, and the card of a new relic. Markers keep clear of them. */
	FBox2D TopBlockRect = FBox2D(ForceInit);
	FBox2D LootCardRect = FBox2D(ForceInit);
	int32 HintStage = -1;
	double HintSince = -100., BattleSeenAt = -100.;
	float HintShow = 0.f;
	bool bBossSeen = false;
	FString BossNameShown, BossHintShown;
	TArray<float> BossMarks;
	float BossShareShown = 0.f, BossShow = 0.f;
	double BossSince = -100., BossGoneAt = -100.;
	int32 LevelSeen = 0;
	uint32 DamageCount = 0;
	double LevelAt = -100.;
	bool DockWaiting[5] = {};
	double DockReadyAt[5] = {-100., -100., -100., -100., -100.};

	// --- Main HUD Sections ---
	void DrawCrosshair();
	void DrawTopRightStageInfo();
	void DrawBottomLeftVitals();
	void DrawBottomCenterAbilities();
	void DrawBottomRightRelics();
	void DrawBossBarAndBanner();
	void DrawObjectiveCompass();
	void DrawInteractPrompt();
	void DrawLootRevealBanner(float DeltaTime);
	void DrawWorldSpaceHealthBars();
	void DrawFloatingDamageNumbers(float DeltaTime);

	// --- Full-Screen Overlays & Menus ---
	void DrawMainMenu(ADuckPlayerController* PC);
	void DrawCharacterSelectScreen(ADuckPlayerController* PC);
	void DrawSandboxPanel(ADuckPlayerController* PC, ADuckPlayerState* PS);
	int32 SandboxSelection = 0;
	int32 SandboxScroll = 0;	// In rows

	// --- Duck Haven (DuckHavenHud.cpp) ---
	struct FHavenPanel;
	void DrawHavenPanel(ADuckPlayerController* PC, ADuckPlayerState* PS);
	void DrawHavenStats(FHavenPanel& Panel, ADuckPlayerState* PS);
	void DrawHavenAltar(FHavenPanel& Panel, ADuckPlayerState* PS);
	/** Gold conversion on arrival and the race clock */
	void DrawHavenStatus(ADuckPlayerState* PS);

	// The way between two realms (DuckArrivalHud.cpp)
	/** The name of the realm and the opening rift. True while the film of the arrival owns the screen. */
	bool DrawArrival(ADuckPlayerController* PC);
	/** The rift that closes over the screen before the party leaves and opens in the next place */
	void DrawRealmTravel(ADuckPlayerController* PC, float DeltaTime);
	/** 0 = nothing but the inside of the rift, 1 = open */
	void DrawRiftTunnel(float Open);
	float SeenRealm = 0.f;
	float RealmAge = 10.f;

	// The ending (DuckEndingHud.cpp)
	/** The film's black bars, captions and skip hint. True while it owns the screen. */
	bool DrawEnding(ADuckPlayerController* PC, ADuckPlayerState* PS);
	/** True while the last boss comes down from his throne */
	bool DrawBossFilm(ADuckPlayerController* PC);
	void DrawWinScreen(ADuckPlayerController* PC, ADuckPlayerState* PS);

	// Buttons of the last frame let a gamepad move between them.
	TArray<FBox2D> HavenButtons;
	int32 HavenFocus = 0;
	bool bHavenGamepad = false;
	double HavenLastDraw = -10.;
	// Stat cards count up to the new value and flash when a purchase arrives.
	float HavenShown[UDuckHavenComponent::NumStats] = {};
	float HavenBonusSeen[UDuckHavenComponent::NumStats] = {};
	float HavenGained[UDuckHavenComponent::NumStats] = {};
	double HavenBoughtAt[UDuckHavenComponent::NumStats] = {-10., -10., -10.};
	EDuckRarity AltarTier = EDuckRarity::Common;
	TArray<FName> AltarGiven, AltarChosen;
	double HavenArrival = -1.;
	double RaceResultAt = -10.;
	EDuckRacePhase RacePhaseSeen = EDuckRacePhase::Idle;
	void DrawOptionsMenu(ADuckPlayerController* PC);
	// Keys and gamepad in Options walk over the controls in the order they were drawn.
	int32 OptionsFocus = 2;
	int32 OptionsCount = 0;
	int32 OptionsDrag = INDEX_NONE;
	uint64 OptionsFrame = 0;
	bool bOptionsKeys = false;
	FVector2D OptionsMouse = FVector2D(-1.f, -1.f);
	void DrawOverlays();
	void DrawInventoryDashboard(ADuckPlayerState* PS);
	/** What the page shows: the last duck and the last thing pointed at */
	TWeakObjectPtr<const ADuckPlayerState> InventoryHolder;
	FName InventoryPick;
	double InventorySeen = -10.;
	/** The returned reference is only valid until the next call */
	FDuckHudHoverTarget& AddHoverTarget(float X, float Y, float Size, const FString& Title, const FString& Subtitle, const FString& Description, FLinearColor Color);
	FDuckHudHoverTarget& AddHoverTargetRect(float X, float Y, float W, float H, const FString& Title, const FString& Subtitle, const FString& Description, FLinearColor Color);
	void DrawHoverTooltip();

	/** Current damage and proc coefficient of whichever argument is set. Empty when there is nothing to add. */
	TArray<FString> GetDetailLines(const class UDuckGameplayAbility* Ability, const class UDuckRelicData* Relic, const class UDuckItemData* Item, const class ADuckPlayerState* Holder = nullptr) const;
	/** True while the player holds Alt to see those lines. */
	bool WantsDetails() const;
	void DrawClassSelectionModal(ADuckPlayerState* PS);

	// --- Party (DuckHUDParty.cpp). Nothing here draws in solo. ---
	struct FMenuSpace;
	FDuckPartyView PartyView;
	void RefreshPartyView(ADuckPlayerController* PC);
	bool IsPartyGuest() const { return PartyView.bInParty && !PartyView.bHost; }
	FString GetPartyWipePrompt() const;

	void DrawMultiplayerScreen(ADuckPlayerController* PC);
	void DrawConnectingCard(ADuckPlayerController* PC, FMenuSpace& U, bool bClick);
	/** A message under the title's list. It is as tall as its text. */
	void DrawTitleNotice(float Left, float Top, float Width, float Scale);
	/** Roster, invite and action buttons on the champion screen, in its 720p units. True when an action ran. */
	bool DrawPartyLobby(ADuckPlayerController* PC, float S, float PanelX, float Left, float Right);
	/** Three-way choice above the start button. Guests see the host's pick, late joiners what they drop into. */
	void DrawDifficultyPicker(ADuckPlayerController* PC, float S, float PanelX);
	FBox2D DifficultyRect = FBox2D(ForceInit);
	/** What a key looks like in every menu. "<", ">", "^" and "v" become arrowheads. Returns its width. */
	float DrawKeyCap(const FMenuSpace& U, const FString& Label, float X, float CY, float H = 22.f, bool bLit = false);
	/** Small lettering with its key, for things few players need. True when clicked. */
	bool DrawQuietLink(const FMenuSpace& U, const TCHAR* Key, const TCHAR* Label, float X, float CY, bool bClick, bool bEnabled = true);
	/** The chosen champion's skins with the focused one's text, on the board beneath the duck */
	void DrawSkinShelf(ADuckPlayerController* PC, const UDuckCharacterClassData* Hero, float S, float PanelX);
	void DrawChampionBackdrop(const UDuckCharacterClassData* Hero, float S, float PanelX);

	void DrawPartyFrames();
	void DrawTeammateMarkers();
	void DrawRiftCountdown();
	void DrawSpectateBar();

	/** Moves a label vertically until it clears the party frames, stage card and labels already placed. Returns its Y. */
	float PlaceMarker(float X, float Y, float W, float H, float MaxY, bool bUpFirst = false);
	TArray<FBox2D> MarkerRects;
	FBox2D PartyFramesRect = FBox2D(ForceInit);
	FBox2D RiftCardRect = FBox2D(ForceInit);

	/** Leaving as host ends the game for everyone, so it takes a second click. */
	void RequestLeaveParty(ADuckPlayerController* PC);
	bool IsLeaveArmed(const ADuckPlayerController* PC) const;
	void DisarmLeave() { LeaveArmedScreen = EDuckMenuScreen::None; bLeaveArmed = false; }
	bool bLeaveArmed = false;
	EDuckMenuScreen LeaveArmedScreen = EDuckMenuScreen::None;

	// --- Collection, skins and achievements (DuckHUDCollection.cpp) ---
	struct FCollectionView;
	void DrawCollectionScreen(ADuckPlayerController* PC);
	/** Like Arrive, but a slow frame does not make it start again. It only does when the thing was not drawn for a few frames. */
	float Enter(uint32 Key, float Seconds = .22f, float Delay = 0.f);
	struct FEntered { double Since = 0.; uint64 Frame = 0; };
	TMap<uint32, FEntered> Entered;
	/** What a relic or item does, as large as the room allows, with its damage numbers while Alt is held */
	void DrawExplanation(const FMenuSpace& U, const FString& Words, const UDuckRelicData* Relic, const UDuckItemData* Item, const ADuckPlayerState* Holder,
		float TX, float Top, float W, float Room, float Size);
	void DrawSkinDetail(const FMenuSpace& U, ADuckPlayerController* PC, const FDuckSkinDef& Skin, bool bClick);
	void DrawLootDetail(const FMenuSpace& U, const FCollectionView& View, int32 Tab);
	/** Column of skin cards beside the champion, in the champion screen's 720p units */
	void DrawSkinPicker(ADuckPlayerController* PC, const UDuckCharacterClassData* Hero, float S, float PanelX);
	static constexpr float SkinPickerWidth = 204.f;
	/** Scroll position in rows, and the focus it last followed */
	int32 CollectionScroll = 0;
	int32 CollectionFocusSeen = -1;
	FVector2D CollectionMouse = FVector2D(-1.f, -1.f);
	bool bCollectionHover = false;	// The pointer moved after the last key press

	void OnAchievementUnlocked(const FDuckAchievementDef& Def);
	void DrawAchievementToast(ADuckPlayerController* PC);
	FDelegateHandle AchievementHandle;
	TArray<FName> ToastQueue;
	float ToastElapsed = 0.f;
	double ToastClock = 0.;

	// --- Run summary (DuckHUDSummary.cpp) ---
	void DrawRunSummary(ADuckPlayerController* PC);
	void DrawSoloSummary(const FMenuSpace& U, const struct FDuckRunSummaryRow& Row, float Count);
	void DrawPartySummary(const FMenuSpace& U, const struct FDuckRunSummary& Run, int32 SelfId, float Count);
	FVector2D SummaryMouse = FVector2D(-1.f, -1.f);
	bool bSummaryDetails = false;	// A party's full table instead of its story
	void DrawPartyDetails(const FMenuSpace& U, const struct FDuckRunSummary& Run, int32 SelfId);

	// --- Random events (DuckHUDEvents.cpp) ---
	void DrawStageEvent();
	/** Pill with a distance over Point, or at the screen's edge when it is out of view */
	void DrawEventMarker(const FVector& Point, const FVector& Ground, const FString& Name, FLinearColor Tint);
	FBox2D EventCardRect = FBox2D(ForceInit);
	double EventChangedAt = -10.;
	uint8 EventStateSeen = 0;
	int32 EventCountSeen = 0;
	double EventCountAt = -10.;

	// --- Pings and emotes (DuckHUDComms.cpp): world pings, bubbles over heroes, the wheel ---
	void DrawComms(ADuckPlayerController* PC);
	void DrawPing(const ADuckPlayerController* PC, const ADuckPlayerState* Sender, const FDuckPing& Ping, float Age);
	void DrawEmoteBubble(const ADuckPlayerController* PC, const ADuckPlayerState* Sender, EDuckEmote Emote, float Age);
	void DrawEmoteWheel(const ADuckPlayerController* PC);
	/** Same colour as the player's party frame and marker */
	FLinearColor GetPlayerColor(const ADuckPlayerState* Player) const;

	double CopiedUntil = 0.0;
	bool bCopyWorked = false;
	int32 GameListOffset = 0;
	float RiftCountdownSpan = 0.f;

	/** Dims the world and draws the window of a full-screen menu. HeadH reaches down to its neck ring. */
	void DrawWindow(float X, float Y, float S, float PanelW, float PanelH, float HeadH);

	/** Helper for word-wrapping body copy inside menu panels */
	TArray<FString> WrapStyledText(const FString& Text, float MaxWidth, EDuckTextStyle Style, float PointSize);
};
