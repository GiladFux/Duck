#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckCharacterClassData.h"
#include "Enemies/DuckEnemyData.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DuckBalance
{
namespace
{
TUniquePtr<FConfigFile> EnemyConfig;
#if WITH_EDITOR
// PIE worlds share loaded asset pointers, including those replicated by inventory.
// Change only the selected fields in memory, then undo them in reverse order.
TArray<TFunction<void()>> Undo;
#endif

TUniquePtr<FConfigFile> Read(const TCHAR* Name)
{
	auto File = MakeUnique<FConfigFile>();
	const FString Path = FPaths::ProjectConfigDir() / TEXT("Balance") / Name;
	FString Contents;
	if (FFileHelper::LoadFileToString(Contents, *Path))
	{
		File->ProcessInputFileContents(Contents, Path);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DuckBalance: cannot read %s; using game defaults."), *Path);
	}
	return File;
}

struct FRow
{
	const FConfigFile& File;
	FString Section;
	UObject* Owner = nullptr;

	void Invalid(const FString& Key, const FString& Value) const
	{
		UE_LOG(LogTemp, Warning, TEXT("DuckBalance: ignored [%s] %s=%s; using default."), *Section, *Key, *Value);
	}

	template<typename T>
	void Set(T& Field, const T& Value) const
	{
#if WITH_EDITOR
		if (GIsEditor && Owner && Owner->IsAsset())
		{
			Undo.Add([Asset = TWeakObjectPtr<UObject>(Owner), Original = Field, &Field]()
			{
				if (Asset.IsValid()) Field = Original;
			});
		}
#endif
		Field = Value;
	}

	void Number(const FString& Key, float& Field, float Min = 0.f, float Max = MAX_flt) const
	{
		FString Raw;
		if (!File.GetString(*Section, *Key, Raw)) return;
		float Value;
		if (!Raw.IsNumeric() || !LexTryParseString(Value, *Raw) || !FMath::IsFinite(Value) || Value < Min || Value > Max)
			Invalid(Key, Raw);
		else if (Field != Value) Set(Field, Value);
	}

	void Integer(const TCHAR* Key, int32& Field, int32 Min = 0) const
	{
		FString Raw;
		if (!File.GetString(*Section, Key, Raw)) return;
		int64 Value;
		if (!Raw.IsNumeric() || Raw.Contains(TEXT(".")) || !LexTryParseString(Value, *Raw) || Value < Min || Value > MAX_int32)
			Invalid(Key, Raw);
		else if (Field != Value) Set(Field, static_cast<int32>(Value));
	}

	void Text(const TCHAR* Key, FText& Field) const
	{
		FString Value;
		if (File.GetString(*Section, Key, Value) && !Value.TrimStartAndEnd().IsEmpty() && Field.ToString() != Value)
			Set(Field, FText::FromString(Value));
	}

	void Rarity(EDuckRarity& Field) const
	{
		FString Raw;
		if (!File.GetString(*Section, TEXT("Rarity"), Raw)) return;
		const int64 Value = StaticEnum<EDuckRarity>()->GetValueByNameString(Raw);
		if (Value < 0 || Value > static_cast<int64>(EDuckRarity::Legendary)) Invalid(TEXT("Rarity"), Raw);
		else if (Field != static_cast<EDuckRarity>(Value)) Set(Field, static_cast<EDuckRarity>(Value));
	}

	void Bonus(const FString& Prefix, FDuckStatBonus& Stats) const
	{
		for (TFieldIterator<FFloatProperty> It(FDuckStatBonus::StaticStruct()); It; ++It)
		{
			Number(Prefix + TEXT(".") + It->GetName(), *It->ContainerPtrToValuePtr<float>(&Stats), -MAX_flt);
		}
	}
};

const TCHAR* BossSection(int32 Stage)
{
	const TCHAR* Sections[] = {TEXT("Boss.PrismWarden"), TEXT("Boss.Eclipse"), TEXT("Boss.Caldera")};
	return Sections[(FMath::Max(Stage, 1) - 1) % 3];
}
}

void Apply(const UDuckContentRegistry& Registry)
{
	const auto Characters = Read(TEXT("Characters.ini"));
	const auto Items = Read(TEXT("Items.ini"));
	EnemyConfig = Read(TEXT("Enemies.ini"));
	for (auto* C : Registry.GetAllClasses())
	{
		FRow Row{*Characters, TEXT("Character.") + C->ClassId.ToString(), C};
		Row.Text(TEXT("DisplayName"), C->DisplayName);
		Row.Text(TEXT("RoleTitle"), C->RoleTitle);
		Row.Text(TEXT("Description"), C->Description);
		Row.Number(TEXT("BaseMaxHealth"), C->BaseMaxHealth, 1);
		Row.Number(TEXT("BaseMaxShield"), C->BaseMaxShield);
		Row.Number(TEXT("BaseAttackPower"), C->BaseAttackPower);
		Row.Number(TEXT("BaseAttackSpeed"), C->BaseAttackSpeed, .01f);
		Row.Number(TEXT("BaseCritChance"), C->BaseCritChance, 0, 1);
		Row.Number(TEXT("BaseArmor"), C->BaseArmor);
		Row.Number(TEXT("BaseMoveSpeed"), C->BaseMoveSpeed, 1);
		Row.Number(TEXT("BaseBonusJumps"), C->BaseBonusJumps);
		Row.Number(TEXT("CharacterScale"), C->CharacterScale, .01f);
	}
	for (auto* E : Registry.GetAllEnemies())
	{
		FRow Row{*EnemyConfig, TEXT("Enemy.") + E->EnemyId.ToString(), E};
		Row.Text(TEXT("DisplayName"), E->DisplayName);
		Row.Text(TEXT("Description"), E->Description);
		Row.Number(TEXT("MinThreatLevel"), E->MinThreatLevel);
		Row.Number(TEXT("DirectorCreditCost"), E->DirectorCreditCost, .01f);
		Row.Number(TEXT("SpawnWeight"), E->SpawnWeight);
		Row.Number(TEXT("BaseHealth"), E->BaseHealth, 1);
		Row.Number(TEXT("BaseAttackPower"), E->BaseAttackPower);
		Row.Number(TEXT("BaseArmor"), E->BaseArmor);
		Row.Number(TEXT("MoveSpeed"), E->MoveSpeed);
		Row.Number(TEXT("AttackRange"), E->AttackRange);
		Row.Number(TEXT("AttackCooldown"), E->AttackCooldown, .01f);
		Row.Integer(TEXT("GoldReward"), E->GoldReward);
		Row.Number(TEXT("RelicDropChance"), E->RelicDropChance, 0, 1);
		Row.Number(TEXT("ShardDropChance"), E->ShardDropChance, 0, 1);
		Row.Number(TEXT("Scale"), E->Scale, .01f);
	}
	for (auto* I : Registry.GetAllItems())
	{
		FRow Row{*Items, TEXT("Item.") + I->ItemId.ToString(), I};
		Row.Text(TEXT("DisplayName"), I->DisplayName);
		Row.Text(TEXT("Description"), I->Description);
		Row.Rarity(I->Rarity);
		Row.Integer(TEXT("GoldValue"), I->GoldValue);
		Row.Integer(TEXT("MaxStack"), I->MaxStack, 1);
		Row.Bonus(TEXT("Equip"), I->EquipStatBonus);
		Row.Bonus(TEXT("Upgrade"), I->PerUpgradeLevelBonus);
		Row.Bonus(TEXT("Buff"), I->ConsumableTempBuff);
		Row.Number(TEXT("ActiveCooldown"), I->ActiveCooldown);
		Row.Number(TEXT("ActiveEffectRadius"), I->ActiveEffectRadius);
		Row.Number(TEXT("ActiveEffectMagnitude"), I->ActiveEffectMagnitude);
		Row.Number(TEXT("ConsumableHealAmount"), I->ConsumableHealAmount);
		Row.Number(TEXT("ConsumableShieldAmount"), I->ConsumableShieldAmount);
		Row.Number(TEXT("ConsumableBuffDuration"), I->ConsumableBuffDuration, .01f);
	}
	for (auto* R : Registry.GetAllRelics())
	{
		FRow Row{*Items, TEXT("Relic.") + R->RelicId.ToString(), R};
		Row.Text(TEXT("DisplayName"), R->DisplayName);
		Row.Text(TEXT("Description"), R->Description);
		Row.Rarity(R->Rarity);
		Row.Bonus(TEXT("Passive"), R->PassiveStatBonus);
		// Keep undo records on the array itself, never on pointers into mutable array storage.
		auto Procs = R->Procs;
		const FRow Effects{*Items, Row.Section};
		for (int32 Index = 0; Index < Procs.Num(); ++Index)
		{
			auto& P = Procs[Index];
			const FString Prefix = FString::Printf(TEXT("Proc%d."), Index + 1);
			Effects.Number(Prefix + TEXT("BaseProcChance"), P.BaseProcChance, 0, 1);
			Effects.Number(Prefix + TEXT("ChancePerExtraStack"), P.ChancePerExtraStack, 0, 1);
			Effects.Number(Prefix + TEXT("BaseMagnitude"), P.BaseMagnitude);
			Effects.Number(Prefix + TEXT("MagnitudePerExtraStack"), P.MagnitudePerExtraStack);
			Effects.Number(Prefix + TEXT("Radius"), P.Radius);
			Effects.Number(Prefix + TEXT("Duration"), P.Duration);
			Effects.Number(Prefix + TEXT("InternalCooldown"), P.InternalCooldown);
			Effects.Bonus(Prefix + TEXT("Buff"), P.TempBuffStats);
		}
		if (!Procs.IsEmpty()) Row.Set(R->Procs, Procs);
	}
	UE_LOG(LogTemp, Display, TEXT("DuckBalance: loaded Config/Balance for %d characters, %d enemies, %d items, %d relics."),
		Registry.GetAllClasses().Num(), Registry.GetAllEnemies().Num(), Registry.GetAllItems().Num(), Registry.GetAllRelics().Num());
}

float BossValue(int32 StageIndex, const TCHAR* Key, float Default)
{
	if (EnemyConfig)
	{
		FRow Row{*EnemyConfig, BossSection(StageIndex)};
		Row.Number(Key, Default, FCString::Strcmp(Key, TEXT("BaseHealth")) == 0 ? 1.f : 0.f);
	}
	return Default;
}

FString BossText(int32 StageIndex, const TCHAR* Key, const FString& Default)
{
	FString Value;
	return EnemyConfig && EnemyConfig->GetString(BossSection(StageIndex), Key, Value) && !Value.IsEmpty() ? Value : Default;
}

#if WITH_EDITOR
void RestoreEditorValues()
{
	for (int32 i = Undo.Num() - 1; i >= 0; --i) Undo[i]();
	Undo.Reset();
	EnemyConfig.Reset();
}
#endif
}
