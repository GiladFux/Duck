#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Items/DuckItemData.h"
#include "Camera/CameraActor.h"
#include "UI/DuckCollectionCatalog.h"

// Skins: core worker. Collection screen navigation: UI worker.

bool ADuckPlayerController::EquipSkin(FName SkinId)
{
	auto* Profile = UDuckProfileSubsystem::Get(this);
	if (!Profile || !Profile->EquipSkin(SkinId)) return false;
	ServerSetSkin(SkinId);
	return true;
}

void ADuckPlayerController::ToggleShowAll()
{
#if !UE_BUILD_SHIPPING
	auto* Profile = UDuckProfileSubsystem::Get(this);
	if (!Profile) return;
	Profile->SetShowAll(!Profile->IsShowingAll());
	// Borrowed skins come off with the view.
	for (const FDuckSkinDef& Skin : DuckSkins::GetAll()) if (Skin.IsDefault()) ServerSetSkin(Profile->GetEquippedSkin(Skin.ClassId));
#endif
}

void ADuckPlayerController::ServerSetSkin_Implementation(FName SkinId)
{
	if (auto* PS = GetPlayerState<ADuckPlayerState>()) PS->SetSkin(SkinId);
}

void ADuckPlayerController::OpenCollection()
{
	// Connected players sit in the lobby. The champion screen shows their skins there.
	if (IsInParty()) return;
	CancelRebind();
	ClearSoloPause();
	LeaveShowcase();
	ActiveTextField = EDuckTextField::None;
	ActiveMenuScreen = EDuckMenuScreen::Collection;
	DuckCollection::OpenTab(*this, DuckCollection::Champions);
	ApplyMenuInputMode(true);
	EnsureMenuCamera();
	if (MenuCameraActor) SetViewTarget(MenuCameraActor);

	// Loot the screen does not list, such as weapons, must not hold the NEW marker on the title screen.
	auto* Profile = UDuckProfileSubsystem::Get(this);
	const auto* Registry = UDuckContentRegistry::Get(this);
	if (!Profile || !Registry) return;
	for (const UDuckItemData* Item : Registry->GetAllItems())
	{
		if (Item && Item->Category != EDuckItemCategory::Consumable && Profile->IsUnseen(Item->ItemId)) Profile->MarkSeen(Item->ItemId);
	}
}

void ADuckPlayerController::HandleCollectionNavigation()
{
	auto Pressed = [this](std::initializer_list<FKey> Keys)
	{
		for (const FKey& Key : Keys) if (WasInputKeyJustPressed(Key)) return true;
		return false;
	};
	if (Pressed({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right }))
	{
		DuckCollection::Close(*this);
		return;
	}
	if (Pressed({ EKeys::U })) { ToggleShowAll(); return; }
	if (Pressed({ EKeys::Q, EKeys::Gamepad_LeftShoulder })) { DuckCollection::OpenTab(*this, CollectionTab - 1); return; }
	if (Pressed({ EKeys::E, EKeys::Gamepad_RightShoulder })) { DuckCollection::OpenTab(*this, CollectionTab + 1); return; }

	const auto Entries = DuckCollection::GetEntries(this, CollectionTab);
	if (Entries.Num() == 0) return;
	CollectionIndex = FMath::Clamp(CollectionIndex, 0, Entries.Num() - 1);
	if (Pressed({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom }))
	{
		const auto& Entry = Entries[CollectionIndex];
		if (Entry.Skin && Entry.bFound) EquipSkin(Entry.Id);
		return;
	}

	const int32 Columns = DuckCollection::GetColumns(CollectionTab);
	const int32 Column = CollectionIndex % Columns;
	const int32 Row = CollectionIndex / Columns;
	const int32 LastRow = (Entries.Num() - 1) / Columns;
	if (Pressed({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }))
	{
		// A short last row catches the columns it does not have.
		if (Row < LastRow) CollectionIndex = FMath::Min(CollectionIndex + Columns, Entries.Num() - 1);
	}
	else if (Pressed({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }))
	{
		if (Row > 0) CollectionIndex -= Columns;
	}
	else if (Pressed({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right }))
	{
		if (Column + 1 < Columns && CollectionIndex + 1 < Entries.Num()) ++CollectionIndex;
	}
	else if (Pressed({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left }))
	{
		if (Column > 0) --CollectionIndex;
	}
}
