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

FString FScenoFixtureActorState::BuildLabel(int32 Index) const
{
	return FormatLabel(TypeId, Index);
}
