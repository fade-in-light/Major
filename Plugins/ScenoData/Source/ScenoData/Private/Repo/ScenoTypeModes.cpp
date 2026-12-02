// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoTypeModes.h"

namespace
{
	/** Lit la chaine entre guillemets qui suit `"name":` a partir de `SearchFrom`. */
	bool ReadStringAfter(const FString& Text, int32 SearchFrom, int32& OutValueStart, int32& OutValueEnd)
	{
		static const FString Key = TEXT("\"name\"");
		const int32 KeyIndex = Text.Find(Key, ESearchCase::CaseSensitive, ESearchDir::FromStart, SearchFrom);
		if (KeyIndex == INDEX_NONE)
		{
			return false;
		}

		const int32 Colon = Text.Find(TEXT(":"), ESearchCase::CaseSensitive, ESearchDir::FromStart, KeyIndex);
		if (Colon == INDEX_NONE)
		{
			return false;
		}

		const int32 OpenQuote = Text.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Colon);
		if (OpenQuote == INDEX_NONE)
		{
			return false;
		}
		const int32 CloseQuote = Text.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, OpenQuote + 1);
		if (CloseQuote == INDEX_NONE)
		{
			return false;
		}

		OutValueStart = OpenQuote + 1;
		OutValueEnd = CloseQuote;
		return true;
	}

	/** Lit l'entier qui suit `"footprint":` apres `SearchFrom`. */
	bool ReadIntAfterFootprint(const FString& Text, int32 SearchFrom, int32& OutValue)
	{
		static const FString Key = TEXT("\"footprint\"");
		const int32 KeyIndex = Text.Find(Key, ESearchCase::CaseSensitive, ESearchDir::FromStart, SearchFrom);
		if (KeyIndex == INDEX_NONE)
		{
			return false;
		}

		const int32 Colon = Text.Find(TEXT(":"), ESearchCase::CaseSensitive, ESearchDir::FromStart, KeyIndex);
		if (Colon == INDEX_NONE)
		{
			return false;
		}

		int32 Index = Colon + 1;
		while (Index < Text.Len() && (Text[Index] == TEXT(' ') || Text[Index] == TEXT('\t')))
		{
			++Index;
		}

		FString Digits;
		while (Index < Text.Len() && (FChar::IsDigit(Text[Index]) || Text[Index] == TEXT('-')))
		{
			Digits.AppendChar(Text[Index]);
			++Index;
		}
		if (Digits.IsEmpty())
		{
			return false;
		}

		OutValue = FCString::Atoi(*Digits);
		return true;
	}
}

namespace ScenoTypeModes
{
	int32 FootprintForMode(const FString& ModesJson, const FString& ModeName)
	{
		if (ModesJson.IsEmpty() || ModeName.IsEmpty())
		{
			return INDEX_NONE;
		}

		int32 SearchFrom = 0;
		while (SearchFrom < ModesJson.Len())
		{
			int32 NameStart = 0;
			int32 NameEnd = 0;
			if (!ReadStringAfter(ModesJson, SearchFrom, NameStart, NameEnd))
			{
				break;
			}

			const FString Name = ModesJson.Mid(NameStart, NameEnd - NameStart);
			int32 Footprint = 0;
			const bool bHasFootprint = ReadIntAfterFootprint(ModesJson, NameEnd, Footprint);

			if (Name.Equals(ModeName, ESearchCase::IgnoreCase) && bHasFootprint)
			{
				return Footprint;
			}
			SearchFrom = NameEnd + 1;
		}

		return INDEX_NONE;
	}

	FString FirstModeName(const FString& ModesJson)
	{
		int32 NameStart = 0;
		int32 NameEnd = 0;
		if (!ReadStringAfter(ModesJson, 0, NameStart, NameEnd))
		{
			return FString();
		}
		return ModesJson.Mid(NameStart, NameEnd - NameStart);
	}

	int32 FirstFootprint(const FString& ModesJson)
	{
		int32 Footprint = 0;
		return ReadIntAfterFootprint(ModesJson, 0, Footprint) ? Footprint : INDEX_NONE;
	}

	int32 CountModes(const FString& ModesJson)
	{
		int32 Count = 0;
		int32 SearchFrom = 0;
		while (SearchFrom < ModesJson.Len())
		{
			int32 NameStart = 0;
			int32 NameEnd = 0;
			if (!ReadStringAfter(ModesJson, SearchFrom, NameStart, NameEnd))
			{
				break;
			}
			++Count;
			SearchFrom = NameEnd + 1;
		}
		return Count;
	}

	int32 ResolveFootprint(const FString& ModesJson, const FString& ModeName, int32 TypeFootprint)
	{
		const int32 FromMode = FootprintForMode(ModesJson, ModeName);
		if (FromMode != INDEX_NONE && FromMode > 0)
		{
			return FromMode;
		}
		// Mode inconnu ou absent du JSON : repli sur le footprint du type (mode par defaut).
		return TypeFootprint > 0 ? TypeFootprint : 0;
	}
}
