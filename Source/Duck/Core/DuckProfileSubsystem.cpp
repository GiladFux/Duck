#include "Core/DuckProfileSubsystem.h"
#include "Async/Async.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckSkins.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"

namespace
{
	const TCHAR* PlayerSlot = TEXT("DuckProfile");
	constexpr uint32 FileMark = 0x4B435544;	// "DUCK"
	constexpr int32 ProfileHeaderSize = 2 * sizeof(uint32);

	constexpr int32 LedgersKept = 16;
	constexpr float CounterSaveDelay = 10.f;	// Counters change all the time during a fight

	FName StatKey(EDuckFeat Feat, FName ClassId, int32 Param)
	{
		return FName(FString::Printf(TEXT("%s.%s.%d"), *StaticEnum<EDuckFeat>()->GetNameStringByValue(int64(Feat)), *ClassId.ToString(), Param));
	}

	// The engine's reader trusts its input, so a checksum keeps a half-written file away from it.
	UDuckProfileSave* Decode(const TArray<uint8>& File)
	{
		if (File.Num() <= ProfileHeaderSize) return nullptr;
		uint32 Header[2];
		FMemory::Memcpy(Header, File.GetData(), ProfileHeaderSize);
		const TArray<uint8> Body(File.GetData() + ProfileHeaderSize, File.Num() - ProfileHeaderSize);
		if (Header[0] != FileMark || Header[1] != FCrc::MemCrc32(Body.GetData(), Body.Num())) return nullptr;
		return Cast<UDuckProfileSave>(UGameplayStatics::LoadGameFromMemory(Body));
	}
}

bool UDuckProfileSubsystem::IsAutomatedRun()
{
	const TCHAR* Args = FCommandLine::Get();
	return FApp::IsUnattended() || GIsAutomationTesting || FParse::Param(Args, TEXT("DuckCoopQA")) ||
		FCString::Stristr(Args, TEXT("-DuckQA=")) || FCString::Stristr(Args, TEXT("Automation RunTest"));
}

UDuckProfileSubsystem* UDuckProfileSubsystem::Get(const UObject* Context)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UDuckProfileSubsystem>() : nullptr;
}

void UDuckProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UDuckContentRegistry>();
	UseSlot(IsAutomatedRun() ? FString() : FString(PlayerSlot));
}

void UDuckProfileSubsystem::Deinitialize()
{
	SaveNow();
	if (Writing.IsValid()) Writing.Wait();
	Super::Deinitialize();
}

void UDuckProfileSubsystem::UseSlot(const FString& NewSlot)
{
	if (Save) SaveNow();
	if (Writing.IsValid()) Writing.Wait();
	Slot = NewSlot;
	bPersistent = !Slot.IsEmpty();
	bDirty = false;
	Save = nullptr;

	TArray<uint8> File;
	if (bPersistent && UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		if (UGameplayStatics::LoadDataFromSlot(File, Slot, 0)) Save = Decode(File);
		if (!Save) UE_LOG(LogTemp, Warning, TEXT("Duck profile '%s' is unreadable. Starting a new one."), *Slot);
	}
	if (!Save)
	{
		Save = NewObject<UDuckProfileSave>(this);
		Save->Version = UDuckProfileSave::CurrentVersion;
	}
	Upgrade();

	// A badge for something that no longer exists could never be cleared. Other unknown ids are kept but ignored.
	TSet<FName> Known;
	for (const FDuckSkinDef& Skin : DuckSkins::GetAll()) Known.Add(Skin.SkinId);
	for (const FDuckAchievementDef& Def : DuckAchievements::GetAll()) Known.Add(Def.Id);
	if (const auto* Registry = GetGameInstance()->GetSubsystem<UDuckContentRegistry>())
	{
		for (const UDuckRelicData* Relic : Registry->GetAllRelics()) if (Relic) Known.Add(Relic->RelicId);
		for (const UDuckItemData* Item : Registry->GetAllItems()) if (Item) Known.Add(Item->ItemId);
	}
	for (auto It = Save->Unseen.CreateIterator(); It; ++It) if (!Known.Contains(*It)) It.RemoveCurrent();

	// Targets may have been lowered since the last session.
	UnlockReached();
}

void UDuckProfileSubsystem::Upgrade()
{
	if (Save->Version >= UDuckProfileSave::CurrentVersion) return;
	// Old values are bests of a single run and must not pass for totals. The furthest stage stays on
	// record, but nothing tells how many runs got there, so it counts for no achievement.
	if (const int32 Stage = Save->Progress.FindRef("Loop"); Stage > 0) Save->Stats.Add(StatKey(EDuckFeat::ReachStage, NAME_None, 0), Stage);
	Save->Progress.Empty();
	Save->Version = UDuckProfileSave::CurrentVersion;
	SaveSoon();
}

void UDuckProfileSubsystem::UnlockReached()
{
	for (const FDuckAchievementDef& Def : DuckAchievements::GetAll())
	{
		if (!IsAchieved(Def.Id) && GetProgress(Def.Id) >= Def.Target) Unlock(Def);
	}
}

bool UDuckProfileSubsystem::IsSkinUnlocked(FName SkinId) const
{
	const FDuckSkinDef* Skin = DuckSkins::Find(SkinId);
	return Skin && (bShowAll || Skin->IsDefault() || Save->Achieved.Contains(Skin->AchievementId));
}

FName UDuckProfileSubsystem::GetEquippedSkin(FName ClassId) const
{
	if (const FName* Borrowed = BorrowedSkins.Find(ClassId)) return *Borrowed;
	const FName Picked = Save->EquippedSkins.FindRef(ClassId);
	const FDuckSkinDef* Skin = DuckSkins::Resolve(ClassId, Picked);
	return Skin && IsSkinUnlocked(Skin->SkinId) ? Skin->SkinId : ClassId;
}

bool UDuckProfileSubsystem::EquipSkin(FName SkinId)
{
	if (!IsSkinUnlocked(SkinId)) return false;
	const FDuckSkinDef* Skin = DuckSkins::Find(SkinId);
	if (!Skin->IsDefault() && !IsAchieved(Skin->AchievementId))
	{
		BorrowedSkins.Add(Skin->ClassId, SkinId);
		return true;
	}
	BorrowedSkins.Remove(Skin->ClassId);
	FName& Picked = Save->EquippedSkins.FindOrAdd(Skin->ClassId);
	if (Picked != SkinId)
	{
		Picked = SkinId;
		SaveSoon();
	}
	return true;
}

void UDuckProfileSubsystem::SetShowAll(bool bShow)
{
	bShowAll = bShow;
	BorrowedSkins.Reset();
}

bool UDuckProfileSubsystem::IsDiscovered(const UDuckRelicData* Relic) const { return Relic && (bShowAll || Save->Relics.Contains(Relic->RelicId)); }
bool UDuckProfileSubsystem::IsDiscovered(const UDuckItemData* Item) const { return Item && (bShowAll || Save->Items.Contains(Item->ItemId)); }

void UDuckProfileSubsystem::Discover(const UDuckRelicData* Relic)
{
	if (!Relic || Relic->RelicId.IsNone() || Save->Relics.Contains(Relic->RelicId)) return;
	Save->Relics.Add(Relic->RelicId);
	// Sacrifices are altar tokens without a place in the collection.
	if (!Relic->IsSacrifice()) Save->Unseen.Add(Relic->RelicId);
	SaveSoon();
}

void UDuckProfileSubsystem::Discover(const UDuckItemData* Item)
{
	if (!Item || Item->ItemId.IsNone() || Save->Items.Contains(Item->ItemId)) return;
	Save->Items.Add(Item->ItemId);
	Save->Unseen.Add(Item->ItemId);
	SaveSoon();
}

bool UDuckProfileSubsystem::IsAchieved(FName AchievementId) const { return Save->Achieved.Contains(AchievementId); }

int32 UDuckProfileSubsystem::GetProgress(FName AchievementId) const
{
	const FDuckAchievementDef* Def = DuckAchievements::Find(AchievementId);
	if (!Def) return 0;
	if (IsAchieved(AchievementId)) return Def->Target;
	return FMath::Clamp(Def->PerRun > 0 ? Save->Stats.FindRef(Def->Id) : GetStat(Def->Feat, Def->ClassId, Def->Param), 0, Def->Target);
}

int32 UDuckProfileSubsystem::GetStat(EDuckFeat Feat, FName ClassId, int32 Param) const { return Save->Stats.FindRef(StatKey(Feat, ClassId, Param)); }

FDuckRunLedger& UDuckProfileSubsystem::OpenLedger(const FGuid& Run)
{
	if (FDuckRunLedger* Open = Save->Runs.FindByPredicate([&Run](const FDuckRunLedger& Ledger) { return Ledger.Run == Run; })) return *Open;
	if (Save->Runs.Num() >= LedgersKept) Save->Runs.RemoveAt(0);
	FDuckRunLedger& Ledger = Save->Runs.AddDefaulted_GetRef();
	Ledger.Run = Run;
	return Ledger;
}

void UDuckProfileSubsystem::Report(const FDuckFeatReport& Report)
{
	if (Report.Value <= 0 || Report.Feat >= EDuckFeat::Num) return;
	FDuckRunLedger& Ledger = OpenLedger(Report.Run);
	int32& Counted = Ledger.Counted.FindOrAdd(FName(FString::Printf(TEXT("%d.%s"), Report.Session, *StatKey(Report.Feat, Report.ClassId, Report.Param).ToString())));
	const int32 New = Report.Value - Counted;
	if (New <= 0) return;
	Counted = Report.Value;

	// Every sum an achievement can ask for: this champion or all of them, this chapter or any.
	const bool bTotal = DuckAchievements::IsTotal(Report.Feat);
	for (const FName ClassId : TSet<FName>{ Report.ClassId, NAME_None })
	{
		for (const int32 Param : TSet<int32>{ Report.Param, 0 })
		{
			int32& Stat = Save->Stats.FindOrAdd(StatKey(Report.Feat, ClassId, Param));
			Stat = bTotal ? int32(FMath::Min<int64>(int64(Stat) + New, MAX_int32)) : FMath::Max(Stat, Report.Value);
		}
	}
	for (const FDuckAchievementDef& Def : DuckAchievements::GetAll())
	{
		if (Def.PerRun <= 0 || Def.Feat != Report.Feat || (Def.Param && Def.Param != Report.Param) || (!Def.ClassId.IsNone() && Def.ClassId != Report.ClassId) ||
			Report.Value < Def.PerRun || Ledger.Counted.Contains(Def.Id)) continue;
		Ledger.Counted.Add(Def.Id, 1);
		++Save->Stats.FindOrAdd(Def.Id);
	}
	SaveSoon(CounterSaveDelay);
	UnlockReached();
}

bool UDuckProfileSubsystem::IsUnseen(FName Id) const { return Save->Unseen.Contains(Id); }
bool UDuckProfileSubsystem::HasUnseen() const { return !Save->Unseen.IsEmpty(); }

void UDuckProfileSubsystem::MarkSeen(FName Id)
{
	if (Save->Unseen.Remove(Id) > 0) SaveSoon();
}

void UDuckProfileSubsystem::Unlock(const FDuckAchievementDef& Def)
{
	Save->Achieved.Add(Def.Id);
	Save->Unseen.Add(Def.Id);
	if (!Def.SkinId.IsNone()) Save->Unseen.Add(Def.SkinId);
	SaveSoon();

	const UWorld* World = GetGameInstance()->GetWorld();
	if (World && World->HasBegunPlay())
	{
		if (USoundBase* Chime = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime")))
		{
			UDuckMusicSubsystem::PlayScaledSfx2D(World, Chime, 0.75f, 1.12f);
		}
	}
	OnAchievementUnlocked.Broadcast(Def);
}

void UDuckProfileSubsystem::SaveSoon(float Delay)
{
	bDirty = true;
	const double At = FPlatformTime::Seconds() + Delay;
	if (!bPersistent || (SaveTicker.IsValid() && SaveAt <= At)) return;
	if (SaveTicker.IsValid()) FTSTicker::RemoveTicker(SaveTicker);
	SaveAt = At;
	SaveTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		SaveTicker.Reset();
		SaveNow();
		return false;
	}), Delay);
}

void UDuckProfileSubsystem::SaveNow()
{
	if (SaveTicker.IsValid())
	{
		FTSTicker::RemoveTicker(SaveTicker);
		SaveTicker.Reset();
	}
	// An editor session can start tests after this profile was opened.
	if (!bDirty || !bPersistent || !Save || (GIsAutomationTesting && Slot == PlayerSlot)) return;
	bDirty = false;

	TArray<uint8> Body;
	if (!UGameplayStatics::SaveGameToMemory(Save, Body)) return;
	const uint32 Header[2] = { FileMark, FCrc::MemCrc32(Body.GetData(), Body.Num()) };
	TArray<uint8> File(reinterpret_cast<const uint8*>(Header), ProfileHeaderSize);
	File.Append(Body);
	// One write at a time, so an older copy never lands last.
	if (Writing.IsValid()) Writing.Wait();
	Writing = Async(EAsyncExecution::ThreadPool, [File = MoveTemp(File), Target = Slot]
	{
		if (!UGameplayStatics::SaveDataToSlot(File, Target, 0)) UE_LOG(LogTemp, Warning, TEXT("Could not save the Duck profile '%s'."), *Target);
	});
}
