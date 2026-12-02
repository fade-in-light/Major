// Copyright Epic Games, Inc. All Rights Reserved.

#include "MVR/ScenoMvrPreview.h"

#include "MVR/MvrParser.h"
#include "HAL/PlatformTime.h"
#include "Model/ScenoImportReport.h"

namespace
{
	/** Nom lisible d'un spec : sans dossier ni extension, en minuscules. */
	FString NormalizeSpec(const FString& Spec)
	{
		FString Name = FPaths::GetBaseFilename(Spec);
		Name.ToLowerInline();
		return Name;
	}
}

int32 FScenoMvrPreview::UnknownSpecCount() const
{
	int32 Count = 0;
	for (const FScenoMvrPreviewSpec& Spec : Specs)
	{
		if (!Spec.bKnown)
		{
			++Count;
		}
	}
	return Count;
}

FString FScenoMvrPreview::Summary() const
{
	if (!bSucceeded)
	{
		return FString::Printf(TEXT("Lecture impossible : %s"), *Error);
	}

	return FString::Printf(
		TEXT("%d fixtures · %d calques · %d univers · %d spec(s) inconnu(s) · %d adresse(s) en double · %.0f ms"),
		Fixtures, Layers, Universes.Num(), UnknownSpecCount(), DuplicateAddresses, ParseMs);
}

FScenoMvrPreview ScenoMvrPreview::Analyze(const FString& FilePath, const TArray<FString>& KnownTypeNames)
{
	FScenoMvrPreview Preview;

	const double StartSeconds = FPlatformTime::Seconds();

	FScenoMvrScene Scene;
	FScenoImportReport Report;
	if (!FMvrParser::ImportFromFile(FilePath, Scene, Report))
	{
		Preview.Error = Report.HasErrors() && Report.Entries.Num() > 0
			? Report.Entries[0].Message
			: FString(TEXT("fichier illisible ou vide"));
		for (const FScenoImportError& Entry : Report.Entries)
		{
			if (Entry.bIsError)
			{
				Preview.Error = Entry.Message;
				break;
			}
		}
		Preview.ParseMs = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;
		return Preview;
	}

	TArray<FString> KnownNames;
	for (const FString& Name : KnownTypeNames)
	{
		KnownNames.Add(NormalizeSpec(Name));
	}

	TSet<int32> SeenUniverses;
	TSet<FString> SeenAddresses;
	TSet<FString> SpecOrder;

	Preview.Layers = Scene.Layers.Num();
	for (const FScenoMvrLayer& Layer : Scene.Layers)
	{
		for (const FScenoFixtureInstance& Fixture : Layer.Fixtures)
		{
			++Preview.Fixtures;
			SeenUniverses.Add(Fixture.Universe);

			const FString Address = FString::Printf(TEXT("%d/%d"), Fixture.Universe, Fixture.Address);
			if (SeenAddresses.Contains(Address))
			{
				++Preview.DuplicateAddresses;
			}
			else
			{
				SeenAddresses.Add(Address);
			}

			const FString Spec = Fixture.GdtfSpec.IsEmpty()
				? FString(TEXT("(sans spec)"))
				: Fixture.GdtfSpec;

			FScenoMvrPreviewSpec* Existing = Preview.Specs.FindByPredicate(
				[&Spec](const FScenoMvrPreviewSpec& Candidate) { return Candidate.Spec == Spec; });
			if (Existing == nullptr)
			{
				FScenoMvrPreviewSpec Entry;
				Entry.Spec = Spec;
				Entry.Count = 1;
				Entry.bKnown = !Fixture.GdtfSpec.IsEmpty() && KnownNames.Contains(NormalizeSpec(Spec));
				Preview.Specs.Add(Entry);
			}
			else
			{
				++Existing->Count;
			}
		}
	}

	Preview.Universes = SeenUniverses.Array();
	Preview.Universes.Sort();

	Preview.Specs.Sort([](const FScenoMvrPreviewSpec& A, const FScenoMvrPreviewSpec& B)
	{
		return A.Spec < B.Spec;
	});

	Preview.bSucceeded = true;
	Preview.ParseMs = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;
	return Preview;
}
