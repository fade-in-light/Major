// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoFixtureNaming.h"

namespace
{
	/** Type de repli : une fixture sans type reste identifiable et nommable. */
	const TCHAR* const DefaultTypeToken = TEXT("fixture");

	/** Suffixe de repli : un identifiant vide ou illisible ne produit pas un label vide. */
	const TCHAR* const UnknownIdSuffix = TEXT("unknown");

	/** Le type sert de jeton dans un nom : ni espace, ni separateur de chemin, ni '_'. */
	FString NormalizeTypeToken(const FString& TypeId)
	{
		FString Token = TypeId.TrimStartAndEnd();
		for (TCHAR& Character : Token)
		{
			if (FChar::IsWhitespace(Character) || Character == TEXT('/')
				|| Character == TEXT('\\') || Character == TEXT('_'))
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

	bool IsDigits(const FString& Text)
	{
		if (Text.IsEmpty())
		{
			return false;
		}
		for (const TCHAR Character : Text)
		{
			if (!FChar::IsDigit(Character))
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * Coupe un label en type et suffixe. Faux si le prefixe manque, si le separateur
	 * manque ou est en bord, ou si le suffixe depasse la longueur admise.
	 */
	bool SplitLabel(const FString& Label, FString& OutType, FString& OutSuffix)
	{
		const FString Prefix(ScenoFixtureNaming::LabelPrefix);
		if (!Label.StartsWith(Prefix, ESearchCase::CaseSensitive))
		{
			return false;
		}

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

		OutType = Rest.Left(SeparatorIndex);
		OutSuffix = Rest.Mid(SeparatorIndex + 1);
		return OutSuffix.Len() <= ScenoFixtureNaming::IdSuffixLength;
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
	FString TypeToken;
	FString Suffix;
	if (!SplitLabel(Label, TypeToken, Suffix))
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

FString ScenoFixtureNaming::TypeToken(const FString& TypeId)
{
	return NormalizeTypeToken(TypeId);
}

bool ScenoFixtureNaming::IsLegacyLabel(const FString& Label)
{
	FString Token;
	FString Suffix;
	if (!SplitLabel(Label, Token, Suffix))
	{
		return false;
	}
	return Suffix.Len() == LegacySuffixLength && IsDigits(Suffix);
}

FString ScenoFixtureNaming::LegacyTypeToken(const FString& Label)
{
	FString Token;
	FString Suffix;
	if (!SplitLabel(Label, Token, Suffix))
	{
		return FString();
	}
	if (Suffix.Len() != LegacySuffixLength || !IsDigits(Suffix))
	{
		return FString();
	}
	return Token;
}

bool ScenoFixtureNaming::IsLegacyLabelFor(const FString& Label, const FString& TypeId,
	const FVector& ActorLocationCm, const FVector& FixtureLocationCm, double ToleranceCm)
{
	// Un seul decoupage de label : le type est lu une fois, puis compare.
	const FString LegacyType = LegacyTypeToken(Label);
	if (LegacyType.IsEmpty() || LegacyType != NormalizeTypeToken(TypeId))
	{
		return false;
	}
	return ActorLocationCm.Equals(FixtureLocationCm, ToleranceCm);
}
