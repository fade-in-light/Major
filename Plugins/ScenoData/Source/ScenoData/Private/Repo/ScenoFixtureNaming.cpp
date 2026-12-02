// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoFixtureNaming.h"

namespace
{
	/** Type de repli : une fixture sans type reste identifiable et nommable. */
	const TCHAR* const DefaultTypeToken = TEXT("fixture");

	/** Suffixe de repli : un identifiant vide ou illisible ne produit pas un label vide. */
	const TCHAR* const UnknownIdSuffix = TEXT("unknown");

	/** Le type sert de jeton dans un nom : ni espace, ni separateur de chemin. */
	FString NormalizeTypeToken(const FString& TypeId)
	{
		FString Token = TypeId.TrimStartAndEnd();
		for (TCHAR& Character : Token)
		{
			if (FChar::IsWhitespace(Character) || Character == TEXT('/') || Character == TEXT('\\'))
			{
				Character = TEXT('-');
			}
			else if (Character == TEXT('_'))
			{
				// Le '_' separe deja les trois morceaux du label : on le remplace.
				Character = TEXT('-');
			}
		}
		return Token.IsEmpty() ? FString(DefaultTypeToken) : Token;
	}

	bool IsAlphanumeric(TCHAR Character)
	{
		return FChar::IsAlnum(Character);
	}
}

FString ScenoFixtureNaming::IdSuffix(const FString& FixtureId)
{
	FString Digits;
	Digits.Reserve(FixtureId.Len());
	for (const TCHAR Character : FixtureId)
	{
		if (IsAlphanumeric(Character))
		{
			Digits.AppendChar(Character);
		}
	}

	if (Digits.IsEmpty())
	{
		return FString(UnknownIdSuffix);
	}
	return Digits.Left(IdSuffixLength);
}

FString ScenoFixtureNaming::MakeLabel(const FString& TypeId, const FString& FixtureId)
{
	return FString::Printf(TEXT("%s%s_%s"),
		LabelPrefix, *NormalizeTypeToken(TypeId), *IdSuffix(FixtureId));
}

bool ScenoFixtureNaming::IsWellFormed(const FString& Label)
{
	const FString Prefix(LabelPrefix);
	if (!Label.StartsWith(Prefix, ESearchCase::CaseSensitive))
	{
		return false;
	}

	// Le suffixe d'identifiant suit le dernier '_' : le type peut donc en contenir
	// aucun (il est normalise), mais on se protege d'un label construit a la main.
	const FString Rest = Label.RightChop(Prefix.Len());
	int32 SeparatorIndex = INDEX_NONE;
	if (!Rest.FindLastChar(TEXT('_'), SeparatorIndex))
	{
		return false;
	}
	if (SeparatorIndex <= 0 || SeparatorIndex == Rest.Len() - 1)
	{
		return false;
	}

	const FString TypeToken = Rest.Left(SeparatorIndex);
	const FString Suffix = Rest.Mid(SeparatorIndex + 1);
	if (Suffix.Len() > IdSuffixLength)
	{
		return false;
	}
	for (const TCHAR Character : Suffix)
	{
		if (!IsAlphanumeric(Character))
		{
			return false;
		}
	}
	for (const TCHAR Character : TypeToken)
	{
		if (!IsAlphanumeric(Character) && Character != TEXT('-'))
		{
			return false;
		}
	}
	return true;
}
