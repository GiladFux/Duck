#include "Core/DuckPlaytestSettings.h"
#include "Core/DuckBalance.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "IAssetViewport.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "LevelEditor.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "DuckPlaytest"

/** Lists the enemy types as checkboxes above the other settings */
class FDuckPlaytestDetails : public IDetailCustomization
{
	static void SetAll(bool bAllowed)
	{
		UDuckPlaytestSettings* Settings = GetMutableDefault<UDuckPlaytestSettings>();
		for (TPair<FName, bool>& Enemy : Settings->EnemyTypes) Enemy.Value = bAllowed;
		Settings->SaveConfig();
	}

public:
	virtual void CustomizeDetails(IDetailLayoutBuilder& Layout) override
	{
		auto MakeButton = [](const FText& Label, bool bAllowed)
		{
			return SNew(SButton).Text(Label).OnClicked_Lambda([bAllowed] { SetAll(bAllowed); return FReply::Handled(); });
		};

		IDetailCategoryBuilder& Category = Layout.EditCategory("Enemies");
		Category.AddCustomRow(LOCTEXT("Types", "Enemy Types"))
		.NameContent()
		[
			SNew(STextBlock).Font(Layout.GetDetailFontBold()).Text(LOCTEXT("Types", "Enemy Types"))
			.ToolTipText(LOCTEXT("TypesTip", "Only ticked types spawn. Changes apply straight away, also while playing."))
		]
		.ValueContent()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(LOCTEXT("All", "All"), true)]
			+ SHorizontalBox::Slot().AutoWidth()[MakeButton(LOCTEXT("None", "None"), false)]
		];

		for (const TPair<FName, bool>& Enemy : GetDefault<UDuckPlaytestSettings>()->EnemyTypes)
		{
			const FName Name = Enemy.Key;
			Category.AddCustomRow(FText::FromName(Name))
			.NameContent().HAlign(HAlign_Left)
			[
				SNew(STextBlock).Font(Layout.GetDetailFont()).Text(FText::FromName(Name)).Margin(FMargin(12.f, 0.f, 0.f, 0.f))
			]
			.ValueContent()
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([Name]
				{
					const bool* bAllowed = GetDefault<UDuckPlaytestSettings>()->EnemyTypes.Find(Name);
					return bAllowed && *bAllowed ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([Name](ECheckBoxState State)
				{
					UDuckPlaytestSettings* Settings = GetMutableDefault<UDuckPlaytestSettings>();
					Settings->EnemyTypes.Add(Name, State == ECheckBoxState::Checked);
					Settings->SaveConfig();
				})
			];
		}
	}
};

/** The "Duck Playtest" panel: choose what spawns and start a run with it. The normal Play button is not affected. */
class FDuckEditorModule : public IModuleInterface
{
	static inline const FName TabId = TEXT("DuckPlaytest");

	bool bPlayRequested = false;
	TUniquePtr<FAutoConsoleCommand> PlayCommand;

public:
	virtual void StartupModule() override
	{
		if (IsRunningCommandlet()) return;

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateRaw(this, &FDuckEditorModule::SpawnTab))
			.SetDisplayName(LOCTEXT("Title", "Duck Playtest"))
			.SetTooltipText(LOCTEXT("TitleTip", "Choose enemy types, spawn rate and more, then start a test run"))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
			.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "PlayWorld.PlayInViewport"));
		FTabManager::RegisterDefaultTabWindowSize(TabId, FVector2D(440.f, 660.f));

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FDuckEditorModule::AddToolbarButton));

		FEditorDelegates::PreBeginPIE.AddRaw(this, &FDuckEditorModule::HandlePlayStarting);
		FEditorDelegates::EndPIE.AddRaw(this, &FDuckEditorModule::HandlePlayEnded);
		FEditorDelegates::CancelPIE.AddRaw(this, &FDuckEditorModule::HandlePlayCancelled);

		PlayCommand = MakeUnique<FAutoConsoleCommand>(TEXT("Duck.Playtest"),
			TEXT("Start a run with the Duck Playtest panel's settings"),
			FConsoleCommandDelegate::CreateRaw(this, &FDuckEditorModule::Play));
	}

	virtual void ShutdownModule() override
	{
		DuckBalance::RestoreEditorValues();
		PlayCommand.Reset();
		FEditorDelegates::PreBeginPIE.RemoveAll(this);
		FEditorDelegates::EndPIE.RemoveAll(this);
		FEditorDelegates::CancelPIE.RemoveAll(this);
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		if (FSlateApplication::IsInitialized()) FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
	}

private:
	void AddToolbarButton()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
		FToolMenuEntry& Button = Toolbar->FindOrAddSection("DuckPlaytest").AddEntry(FToolMenuEntry::InitToolBarButton(
			TabId,
			FUIAction(FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(TabId); })),
			LOCTEXT("Button", "Duck Playtest"),
			LOCTEXT("ButtonTip", "Open the test run settings: enemy types, spawn rate and more"),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Details")));
		Button.StyleNameOverride = "CalloutToolbar";
	}

	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs&)
	{
		UDuckPlaytestSettings* Settings = GetMutableDefault<UDuckPlaytestSettings>();
		Settings->RefreshContent();

		FDetailsViewArgs Args;
		Args.bAllowSearch = false;
		Args.bHideSelectionTip = true;
		Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
		const TSharedRef<IDetailsView> Details =
			FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
		Details->RegisterInstancedCustomPropertyLayout(UDuckPlaytestSettings::StaticClass(),
			FOnGetDetailCustomizationInstance::CreateLambda([] { return MakeShared<FDuckPlaytestDetails>(); }));
		Details->SetObject(Settings);

		return SNew(SDockTab).TabRole(NomadTab)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.f)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
				.HAlign(HAlign_Center)
				.OnClicked_Lambda([this]
				{
					if (GEditor->IsPlaySessionInProgress()) GEditor->RequestEndPlayMap();
					else Play();
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text_Lambda([]
					{
						return GEditor->IsPlaySessionInProgress() ? LOCTEXT("Stop", "Stop") : LOCTEXT("Play", "Play With These Settings");
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.f, 0.f, 8.f, 8.f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.Text(LOCTEXT("OpenBalance", "Open Balance Folder"))
				.ToolTipText(LOCTEXT("OpenBalanceTip", "Edit Characters.ini, Enemies.ini, Stages.ini or Relics.ini. Save and start Play again to apply changes."))
				.OnClicked_Lambda([]
				{
					const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir() / TEXT("Balance"));
					FPlatformProcess::ExploreFolder(*Folder);
					return FReply::Handled();
				})
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				Details
			]
		];
	}

	void Play()
	{
		if (GEditor->IsPlaySessionInProgress()) return;

		UDuckPlaytestSettings* Settings = GetMutableDefault<UDuckPlaytestSettings>();
		Settings->RefreshContent();

		// One local player in this process, whatever the normal Play button is set to
		ULevelEditorPlaySettings* PlaySettings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
		PlaySettings->SetPlayNetMode(PIE_Standalone);
		PlaySettings->SetPlayNumberOfClients(1);
		PlaySettings->SetRunUnderOneProcess(true);
		PlaySettings->bLaunchSeparateServer = false;

		FRequestPlaySessionParams Params;
		Params.EditorPlaySettings = PlaySettings;
		if (const TSharedPtr<IAssetViewport> Viewport = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor").GetFirstActiveViewport())
		{
			Params.DestinationSlateViewport = Viewport;
		}
		bPlayRequested = true;
		GEditor->RequestPlaySession(Params);
	}

	void HandlePlayStarting(bool)
	{
		UDuckPlaytestSettings::bRunActive = bPlayRequested;
		bPlayRequested = false;
	}

	void HandlePlayEnded(bool) { HandlePlayCancelled(); }

	void HandlePlayCancelled()
	{
		DuckBalance::RestoreEditorValues();
		UDuckPlaytestSettings::bRunActive = false;
		bPlayRequested = false;
	}
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FDuckEditorModule, DuckEditor);
