// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoCableLabels.h"

namespace
{
	constexpr int32 PrefixLength = 3;

	/** Chiffres seulement, sinon 0 : « COU-01a » n'est pas un numero. */
	int32 ParseDigits(const FString& Text)
	{
		if (Text.IsEmpty())
		{
			return 0;
		}
		for (const TCHAR Character : Text)
		{
			if (!FChar::IsDigit(Character))
			{
				return 0;
			}
		}
		return FCString::Atoi(*Text);
	}
}

const TCHAR* ScenoCableLabels::DefaultPrefix()
{
	return TEXT("CAB");
}

FString ScenoCableLabels::MakePrefix(const FString& LayerName)
{
	FString Prefix;
	Prefix.Reserve(PrefixLength);
	for (const TCHAR Character : LayerName)
	{
		if (!FChar::IsAlnum(Character))
		{
			continue;
		}
		Prefix.AppendChar(FChar::ToUpper(Character));
		if (Prefix.Len() == PrefixLength)
		{
			break;
		}
	}
	return Prefix.IsEmpty() ? FString(DefaultPrefix()) : Prefix;
}

FString ScenoCableLabels::FormatLabel(const FString& Prefix, int32 Number)
{
	const FString Code = Prefix.TrimStartAndEnd().IsEmpty() ? FString(DefaultPrefix())
		: Prefix.TrimStartAndEnd().ToUpper();
	return FString::Printf(TEXT("%s-%03d"), *Code, FMath::Max(0, Number));
}

int32 ScenoCableLabels::ParseNumber(const FString& Label, const FString& Prefix)
{
	const FString Code = Prefix.TrimStartAndEnd().ToUpper();
	if (Code.IsEmpty() || Label.Len() <= Code.Len() + 1)
	{
		return 0;
	}

	FString Head;
	FString Tail;
	// Le format attendu est `<code>-<chiffres>` : tout le reste est ignore (0).
	if (!Label.Split(TEXT("-"), &Head, &Tail))
	{
		return 0;
	}
	if (!Head.Equals(Code, ESearchCase::IgnoreCase))
	{
		return 0;
	}
	return ParseDigits(Tail);
}

int32 ScenoCableLabels::NextNumber(const TArray<FString>& ExistingLabels, const FString& Prefix)
{
	int32 Highest = 0;
	for (const FString& Label : ExistingLabels)
	{
		Highest = FMath::Max(Highest, ParseNumber(Label, Prefix));
	}
	return Highest + 1;
}

FString ScenoCableLabels::NextLabel(const TArray<FString>& ExistingLabels, const FString& LayerName)
{
	const FString Prefix = MakePrefix(LayerName);
	return FormatLabel(Prefix, NextNumber(ExistingLabels, Prefix));
}

bool ScenoCableLabels::AssignLabel(FScenoCable& Cable, const TArray<FScenoCable>& ProjectCables,
	const FString& LayerName)
{
	if (!Cable.Label.IsEmpty())
	{
		return false;
	}
	TArray<FString> Existing;
	Existing.Reserve(ProjectCables.Num());
	for (const FScenoCable& Other : ProjectCables)
	{
		if (!Other.Label.IsEmpty())
		{
			Existing.Add(Other.Label);
		}
	}
	Cable.Label = NextLabel(Existing, LayerName);
	return true;
}
