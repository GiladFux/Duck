#include "UI/DuckSandboxCatalog.h"
#include "Core/DuckContentRegistry.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"

namespace DuckSandbox
{
	struct FTagInfo { const TCHAR* Label; const TCHAR* Keywords; };
	static constexpr FTagInfo Info[] = {
		{TEXT("Fire"), TEXT("burn flame scorch thermal shatter overload")},
		{TEXT("Frost"), TEXT("ice cold chill freeze thermal shatter superconduct")},
		{TEXT("Lightning"), TEXT("electric shock charged chain overload superconduct")},
		{TEXT("Arcane"), TEXT("magic")},
		{TEXT("Pierce"), TEXT("piercing penetrate")},
		{TEXT("Bounce"), TEXT("ricochet bouncing")},
		{TEXT("Split"), TEXT("shard fracture refract")},
		{TEXT("Homing"), TEXT("guided seeking tracking")},
		{TEXT("Blast"), TEXT("explosion explosive splash aoe radius")},
		{TEXT("Size"), TEXT("larger growth")},
		{TEXT("Speed"), TEXT("velocity faster")},
		{TEXT("Dash"), TEXT("dodge crescent")},
		{TEXT("Volley"), TEXT("wave crescent bolt primary")},
		{TEXT("Orbit"), TEXT("prism secondary special crit")},
		{TEXT("Trigger"), TEXT("extra attack")},
		{TEXT("Owned"), TEXT("held equipped")}
	};
	static_assert(UE_ARRAY_COUNT(Info) == static_cast<int32>(ETag::Count));

	namespace
	{
		FString NormalizeSearchText(const FString& Text)
		{
			return Text.Replace(TEXT("'"), TEXT(""));
		}

		bool IsWordChar(TCHAR Ch)
		{
			return FChar::IsAlpha(Ch) || FChar::IsDigit(Ch);
		}

		bool ContainsWordMatch(const FString& Text, const FString& Word, bool bRequireEndBoundary)
		{
			if (Text.IsEmpty() || Word.IsEmpty() || Word.Len() > Text.Len())
			{
				return false;
			}
			int32 SearchFrom = 0;
			while (SearchFrom <= Text.Len() - Word.Len())
			{
				const int32 Found = Text.Find(Word, ESearchCase::IgnoreCase, ESearchDir::FromStart, SearchFrom);
				if (Found == INDEX_NONE)
				{
					return false;
				}
				const bool bStartOk = (Found == 0) || !IsWordChar(Text[Found - 1]);
				const int32 EndIdx = Found + Word.Len();
				const bool bEndOk = !bRequireEndBoundary || (EndIdx >= Text.Len()) || !IsWordChar(Text[EndIdx]);
				if (bStartOk && bEndOk)
				{
					return true;
				}
				SearchFrom = Found + 1;
			}
			return false;
		}

		bool ContainsWord(const FString& Text, const FString& Word)
		{
			return ContainsWordMatch(Text, Word, true);
		}

		bool ContainsWordPrefix(const FString& Text, const FString& Word)
		{
			return ContainsWordMatch(Text, Word, false);
		}

		bool MatchesActiveTagWord(uint32 ChoiceTags, const FString& Word)
		{
			for (int32 I = 0; I < UE_ARRAY_COUNT(Info); ++I)
			{
				if ((ChoiceTags & (1u << I)) == 0)
				{
					continue;
				}
				const FString TagLabel(Info[I].Label);
				const FString TagKeywords(Info[I].Keywords);
				if (ContainsWordPrefix(TagLabel, Word) || ContainsWord(TagKeywords, Word))
				{
					return true;
				}
			}
			return false;
		}

		bool MatchesActiveTagPhrase(uint32 ChoiceTags, const FString& Phrase)
		{
			for (int32 I = 0; I < UE_ARRAY_COUNT(Info); ++I)
			{
				if ((ChoiceTags & (1u << I)) == 0)
				{
					continue;
				}
				const FString TagLabel(Info[I].Label);
				const FString TagKeywords(Info[I].Keywords);
				if (TagLabel.Equals(Phrase, ESearchCase::IgnoreCase) || ContainsWord(TagKeywords, Phrase))
				{
					return true;
				}
			}
			return false;
		}
	}

	const TCHAR* Label(ETag Tag) { return Info[static_cast<uint8>(Tag)].Label; }

	uint32 TagsFor(const UDuckRelicData& Relic)
	{
		const auto& S = Relic.Synergy;
		uint32 Tags = 0;
		auto Mark = [&](ETag Tag, bool bSet) { if (bSet) Tags |= Bit(Tag); };
		Mark(ETag::Fire, S.ElementFlags & DuckSynergyElement::Fire);
		Mark(ETag::Frost, S.ElementFlags & DuckSynergyElement::Frost);
		Mark(ETag::Lightning, S.ElementFlags & DuckSynergyElement::Lightning);
		Mark(ETag::Arcane, S.ElementFlags & DuckSynergyElement::Arcane);
		Mark(ETag::Pierce, S.Pierce > 0);
		Mark(ETag::Bounce, S.Bounces > 0);
		Mark(ETag::Split, S.Splits > 0);
		Mark(ETag::Homing, S.Homing > 0);
		Mark(ETag::Blast, S.BlastRadius > 0);
		Mark(ETag::Size, S.SizeBonus > 0);
		Mark(ETag::Speed, S.SpeedBonus > 0);
		Mark(ETag::Dash, S.DashCount > 0);
		Mark(ETag::Volley, S.WaveCount > 0);
		Mark(ETag::Orbit, S.OrbitalCount > 0);
		Mark(ETag::Trigger, S.TriggerVolleyCount > 0 || S.DashCount > 0 || S.WaveCount > 0 || S.OrbitalCount > 0 ||
			Relic.Procs.ContainsByPredicate([](const auto& Proc) { return Proc.ProcType == EDuckRelicProcType::HomingMissiles; }));
		return Tags;
	}

	FString TagLine(uint32 Tags)
	{
		FString Result;
		for (int32 I = 0; I < static_cast<int32>(ETag::Owned); ++I)
		{
			const ETag Tag = static_cast<ETag>(I);
			if (!(Tags & Bit(Tag))) continue;
			if (!Result.IsEmpty()) Result += TEXT(" · ");
			Result += Label(Tag);
		}
		return Result;
	}

	int32 FFilter::EvaluateSearch(const FChoice& C, const FString& NormalizedQuery, const TArray<FString>& Words) const
	{
		if (Words.IsEmpty())
		{
			return 0;
		}

		const FString NormName = NormalizeSearchText(C.Name);
		const FString NormId = NormalizeSearchText(
			C.Relic ? C.Relic->RelicId.ToString() : (C.Item ? C.Item->ItemId.ToString() : FString()));
		const FString RarityName = DuckColors::GetRarityName(C.Rarity);
		const FString NormDesc = NormalizeSearchText(
			C.Relic ? C.Relic->Description.ToString() : (C.Item ? C.Item->Description.ToString() : FString()));
		const FString CategoryKeywords = C.Item
			? (C.Item->Category == EDuckItemCategory::Weapon ? FString(TEXT("weapon weapons")) : FString(TEXT("active equipment consumable items")))
			: FString();

		int32 TotalScore = 0;
		for (const FString& RawWord : Words)
		{
			const FString Word = NormalizeSearchText(RawWord);
			if (Word.IsEmpty())
			{
				continue;
			}

			int32 NameScore = 0;
			if (ContainsWord(NormName, Word))
			{
				NameScore = 300;
			}
			else if (ContainsWordPrefix(NormName, Word))
			{
				NameScore = 240;
			}
			else if (Word.Len() >= 4 && NormName.Contains(Word, ESearchCase::IgnoreCase))
			{
				// Compound-name match (e.g. "fire" in "Sunfire") without letting 3-char "ice" hit "Chalice".
				NameScore = 180;
			}
			else if (!NormId.IsEmpty() && NormId.Equals(Word, ESearchCase::IgnoreCase))
			{
				NameScore = 240;
			}

			int32 TagScore = 0;
			if (MatchesActiveTagWord(C.Tags, Word) || (!CategoryKeywords.IsEmpty() && ContainsWordPrefix(CategoryKeywords, Word)))
			{
				TagScore = 200;
			}

			const int32 RarityScore = RarityName.Equals(Word, ESearchCase::IgnoreCase) ? 140 : 0;

			int32 DescScore = 0;
			if (ContainsWord(NormDesc, Word))
			{
				DescScore = 40;
			}
			else if (Word.Len() >= 4 && !Word.Equals(TEXT("fire"), ESearchCase::IgnoreCase) && ContainsWordPrefix(NormDesc, Word))
			{
				// Allow 4+ char stems/plurals ("crit"->"crits", "kill"->"kills", "heal"->"healing", "wave"->"waves")
				// while preventing element query "fire" from falsely matching the verb "fires".
				DescScore = 25;
			}

			const int32 WordScore = (NameScore > 0 || TagScore > 0)
				? (NameScore + TagScore)
				: FMath::Max(RarityScore, DescScore);
			if (WordScore <= 0)
			{
				return 0;
			}
			TotalScore += WordScore;
		}

		if (TotalScore <= 0)
		{
			return 0;
		}

		const FString CleanQuery = NormalizeSearchText(NormalizedQuery).TrimStartAndEnd();
		if (!CleanQuery.IsEmpty())
		{
			if (NormName.Equals(CleanQuery, ESearchCase::IgnoreCase) || (!NormId.IsEmpty() && NormId.Equals(CleanQuery, ESearchCase::IgnoreCase)))
			{
				TotalScore += 1000;
			}
			else if (NormName.StartsWith(CleanQuery, ESearchCase::IgnoreCase))
			{
				TotalScore += 500;
			}
			else if (MatchesActiveTagPhrase(C.Tags, CleanQuery) || (!CategoryKeywords.IsEmpty() && ContainsWord(CategoryKeywords, CleanQuery)))
			{
				TotalScore += 350;
			}
		}

		return TotalScore;
	}

	bool FFilter::Matches(const FChoice& C, const TArray<FString>& Words) const
	{
		if (Tags && (bMatchAll ? (Tags & C.Tags) != Tags : !(Tags & C.Tags))) return false;
		if (Words.IsEmpty()) return true;
		const FString NormalizedQuery = FString::Join(Words, TEXT(" "));
		return EvaluateSearch(C, NormalizedQuery, Words) > 0;
	}

	bool FFilter::Before(const FChoice& A, const FChoice& B) const
	{
		if (A.SearchScore != B.SearchScore) return A.SearchScore > B.SearchScore;
		if (Sort == ESort::Rarity && A.Rarity != B.Rarity) return A.Rarity > B.Rarity;
		if (Sort == ESort::Synergy)
		{
			// Group by the first checked trait on the card, independent of stacks.
			const uint32 Left = FMath::CountTrailingZeros(A.Tags & ~Bit(ETag::Owned));
			const uint32 Right = FMath::CountTrailingZeros(B.Tags & ~Bit(ETag::Owned));
			if (Left != Right) return Left < Right;
		}
		return A.Name.Compare(B.Name, ESearchCase::IgnoreCase) < 0;
	}

	TArray<FChoice> BuildChoices(
		const UDuckContentRegistry& Registry,
		const UDuckRelicComponent* Relics,
		int32 Tab,
		const FFilter& Filter,
		const UDuckInventoryComponent* Inv)
	{
		TArray<FChoice> Choices;
		TArray<FString> Words;
		NormalizeSearchText(Filter.Query).ParseIntoArrayWS(Words);
		const FString NormalizedQuery = FString::Join(Words, TEXT(" "));

		auto TryAdd = [&](FChoice&& Choice)
		{
			if (Filter.Tags && (Filter.bMatchAll ? (Filter.Tags & Choice.Tags) != Filter.Tags : !(Filter.Tags & Choice.Tags)))
			{
				return;
			}
			if (!Words.IsEmpty())
			{
				Choice.SearchScore = Filter.EvaluateSearch(Choice, NormalizedQuery, Words);
				if (Choice.SearchScore <= 0)
				{
					return;
				}
			}
			Choices.Add(MoveTemp(Choice));
		};

		if (Tab == 1)
		{
			for (UDuckItemData* Item : Registry.GetAllItems())
			{
				if (!Item || (Item->Category != EDuckItemCategory::Weapon && Item->Category != EDuckItemCategory::Consumable))
				{
					continue;
				}
				const bool bEquipped = Inv && (Inv->EquippedWeapon == Item || Inv->ActiveItem == Item);
				FChoice Choice;
				Choice.Name = Item->DisplayName.ToString();
				Choice.Item = Item;
				Choice.Rarity = Item->Rarity;
				Choice.Tags = bEquipped ? Bit(ETag::Owned) : 0u;
				TryAdd(MoveTemp(Choice));
			}
		}
		else
		{
			for (UDuckRelicData* Relic : Registry.GetAllRelics())
			{
				if (!Relic)
				{
					continue;
				}
				uint32 Tags = TagsFor(*Relic);
				if (Relics && Relics->GetRelicStacks(Relic) > 0)
				{
					Tags |= Bit(ETag::Owned);
				}
				FChoice Choice;
				Choice.Name = Relic->DisplayName.ToString();
				Choice.Relic = Relic;
				Choice.Rarity = Relic->Rarity;
				Choice.Tags = Tags;
				TryAdd(MoveTemp(Choice));
			}
		}

		Choices.Sort([&Filter](const FChoice& A, const FChoice& B) { return Filter.Before(A, B); });
		return Choices;
	}
}
