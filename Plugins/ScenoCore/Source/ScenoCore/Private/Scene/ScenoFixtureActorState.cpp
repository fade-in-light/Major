// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoFixtureActorState.h"

bool FScenoFixtureActorState::IsValidPatch(FString& OutError) const
{
	OutError.Reset();

	if (TypeId.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("type manquant");
		return false;
	}
	if (Universe < MinUniverse || Universe > MaxUniverse)
	{
		OutError = FString::Printf(TEXT("univers hors limites (%d..%d) : %d"),
			MinUniverse, MaxUniverse, Universe);
		return false;
	}
	if (Address < MinAddress || Address > MaxAddress)
	{
		OutError = FString::Printf(TEXT("adresse hors limites (%d..%d) : %d"),
			MinAddress, MaxAddress, Address);
		return false;
	}
	return true;
}

FString FScenoFixtureActorState::PatchString() const
{
	return FString::Printf(TEXT("%d/%d"), Universe, Address);
}

int32 FScenoFixtureActorState::FootprintFromMode() const
{
	// Un mode GDTF s'appelle "Basic", jamais "16" : le footprint reel vient du type (E10).
	// On ne devine rien ici, on renvoie 0.
	return 0;
}

FString FScenoFixtureActorState::FormatLabel(const FString& ShortName, int32 Index)
{
	FString Prefix = ShortName.TrimStartAndEnd().ToUpper();
	if (Prefix.IsEmpty())
	{
		Prefix = TEXT("FX");
	}
	if (Prefix.Len() > 4)
	{
		Prefix = Prefix.Left(4);
	}

	// Largeur minimale de 2, jamais de troncature : 100 donne MH-100, pas MH-10.
	return FString::Printf(TEXT("%s-%02d"), *Prefix, FMath::Max(0, Index) + 1);
}

FString FScenoFixtureActorState::PrefixFromTypeId(const FString& TypeId)
{
	// Separation sur les separateurs usuels et sur les majuscules internes (camelCase),
	// puis on jette les segments generiques et numeriques.
	FString Spaced;
	Spaced.Reserve(TypeId.Len() + 8);
	for (int32 Index = 0; Index < TypeId.Len(); ++Index)
	{
		const TCHAR Char = TypeId[Index];
		if (Index > 0 && FChar::IsUpper(Char) && FChar::IsLower(TypeId[Index - 1]))
		{
			Spaced += TEXT(' ');
		}
		const bool bSeparator = Char == TEXT('.') || Char == TEXT('_') || Char == TEXT('-')
			|| Char == TEXT(' ') || Char == TEXT('/');
		Spaced += bSeparator ? TEXT(' ') : Char;
	}

	TArray<FString> Segments;
	Spaced.ParseIntoArray(Segments, TEXT(" "), true);

	auto IsGeneric = [](const FString& Segment)
	{
		return Segment.Equals(TEXT("type"), ESearchCase::IgnoreCase)
			|| Segment.Equals(TEXT("fixture"), ESearchCase::IgnoreCase)
			|| Segment.Equals(TEXT("fixtures"), ESearchCase::IgnoreCase)
			|| Segment.Equals(TEXT("gdtf"), ESearchCase::IgnoreCase)
			|| Segment.Equals(TEXT("sceno"), ESearchCase::IgnoreCase)
			|| Segment.Equals(TEXT("default"), ESearchCase::IgnoreCase);
	};

	TArray<FString> Useful;
	for (const FString& Segment : Segments)
	{
		if (Segment.IsEmpty() || IsGeneric(Segment))
		{
			continue;
		}
		bool bAllDigits = true;
		for (const TCHAR Char : Segment)
		{
			if (!FChar::IsDigit(Char))
			{
				bAllDigits = false;
				break;
			}
		}
		if (bAllDigits)
		{
			continue;
		}
		Useful.Add(Segment);
	}

	if (Useful.Num() == 0)
	{
		return TEXT("FX");
	}

	// Plusieurs mots : initiales (`moving head` -> MH). Un seul mot : ses deux premieres lettres
	// (`movinghead` -> MO), faute de mieux devinable sans le catalogue (E10 fournira le nom court).
	FString Prefix;
	if (Useful.Num() >= 2)
	{
		for (int32 Index = 0; Index < Useful.Num() && Prefix.Len() < 3; ++Index)
		{
			Prefix.AppendChar(FChar::ToUpper(Useful[Index][0]));
		}
	}
	else
	{
		Prefix = Useful[0].Left(2).ToUpper();
		if (Prefix.Len() < 2)
		{
			Prefix.AppendChar(Prefix[0]);
		}
	}
	return Prefix;
}

FString FScenoFixtureActorState::BuildLabel(int32 Index) const
{
	return FormatLabel(PrefixFromTypeId(TypeId), Index);
}
