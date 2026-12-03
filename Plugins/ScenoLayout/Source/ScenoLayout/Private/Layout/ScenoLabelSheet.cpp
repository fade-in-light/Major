// Copyright Epic Games, Inc. All Rights Reserved.

#include "Layout/ScenoLabelSheet.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureNaming.h"
#include "Repo/ScenoFixtureRepo.h"

namespace
{
	/** Bande d'en-tete et de pied de page : les cellules ne l'utilisent jamais. */
	constexpr double HeaderBand = 12.0;

	/** Nom imprime quand l'extremite designe une fixture absente du projet. */
	const TCHAR* const UnknownEndpoint = TEXT("inconnue");
}

double ScenoLabelSheet::HeaderBandMm()
{
	return HeaderBand;
}

FString ScenoLabelSheet::EndpointName(const FString& FixtureId, const FString& TypeName)
{
	const FString Suffix = ScenoFixtureNaming::IdSuffix(FixtureId);
	if (TypeName.IsEmpty())
	{
		return Suffix;
	}
	return FString::Printf(TEXT("%s %s"), *TypeName, *Suffix);
}

FString ScenoLabelSheet::FormatDetail(const FScenoCableLabel& Label)
{
	const FString Connector = Label.Connector.IsEmpty() ? FString(TEXT("?")) : Label.Connector;
	return FString::Printf(TEXT("%s - %.1f m"), *Connector, Label.LengthM);
}

void ScenoLabelSheet::BuildCellLines(const FScenoCableLabel& Label, TArray<FString>& OutLines)
{
	OutLines.Reset();
	OutLines.Add(Label.Label);
	OutLines.Add(FString::Printf(TEXT("DE %s"), *Label.From));
	OutLines.Add(FString::Printf(TEXT("VERS %s"), *Label.To));
	OutLines.Add(FormatDetail(Label));
}

void ScenoLabelSheet::ComputeGrid(const FScenoLabelSheetOptions& Options, int32& OutColumns, int32& OutRows)
{
	const FScenoVec2 Paper = ScenoLayoutPaper::SizeMm(Options.Paper, Options.bLandscape);
	const double Width = FMath::Max(10.0, Options.LabelWidthMm);
	const double Height = FMath::Max(10.0, Options.LabelHeightMm);
	const double Gutter = FMath::Max(0.0, Options.GutterMm);
	const double UsableWidth = FMath::Max(0.0, Paper.X - 2.0 * Options.MarginMm);
	const double UsableHeight = FMath::Max(0.0, Paper.Y - 2.0 * Options.MarginMm - HeaderBand);

	OutColumns = FMath::Max(1, FMath::FloorToInt((UsableWidth + Gutter) / (Width + Gutter)));
	OutRows = FMath::Max(1, FMath::FloorToInt((UsableHeight + Gutter) / (Height + Gutter)));
}

int32 ScenoLabelSheet::ComputePageCount(int32 LabelCount, const FScenoLabelSheetOptions& Options)
{
	if (LabelCount <= 0)
	{
		return 0;
	}
	int32 Columns = 0;
	int32 Rows = 0;
	ComputeGrid(Options, Columns, Rows);
	const int32 PerPage = FMath::Max(1, Columns * Rows);
	return FMath::DivideAndRoundUp(LabelCount, PerPage);
}

bool ScenoLabelSheet::Collect(FScenoDatabase& Database, const FString& ProjectId,
	const FScenoLabelSheetOptions& Options, TArray<FScenoCableLabel>& OutLabels,
	FScenoLabelSheetSummary& OutSummary, FString& OutError)
{
	OutLabels.Reset();
	OutSummary = FScenoLabelSheetSummary();
	OutError.Reset();

	FScenoCableRepo Cables(Database);
	TArray<FScenoCable> CableRows;
	Cables.ListByProject(ProjectId, CableRows);
	OutSummary.CableCount = CableRows.Num();

	// Extremites : nom de type (lisible) + suffixe stable de l'identifiant (unique).
	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> FixtureRows;
	Fixtures.ListByProject(ProjectId, FixtureRows);

	TMap<FString, FString> TypeNameById;
	TMap<FString, FString> EndpointById;
	for (const FScenoFixture& Fixture : FixtureRows)
	{
		FString* TypeName = TypeNameById.Find(Fixture.TypeId);
		if (TypeName == nullptr)
		{
			FScenoFixtureTypeRow Type;
			FString Resolved;
			if (Fixtures.GetType(Fixture.TypeId, Type))
			{
				Resolved = Type.Name.IsEmpty() ? Type.Id : Type.Name;
			}
			TypeName = &TypeNameById.Add(Fixture.TypeId, Resolved);
		}
		EndpointById.Add(Fixture.Id, EndpointName(Fixture.Id, *TypeName));
	}

	for (const FScenoCable& Cable : CableRows)
	{
		if (Cable.Label.IsEmpty())
		{
			++OutSummary.UnlabeledCount;
			continue;
		}

		FScenoCableLabel Label;
		Label.Label = Cable.Label;
		const FString* From = EndpointById.Find(Cable.FromFixture);
		const FString* To = EndpointById.Find(Cable.ToFixture);
		Label.From = From != nullptr ? *From : FString(UnknownEndpoint);
		Label.To = To != nullptr ? *To : FString(UnknownEndpoint);
		Label.Connector = Cable.Connector;
		Label.LengthM = Cable.LengthM;
		OutLabels.Add(Label);
	}

	OutLabels.Sort([](const FScenoCableLabel& Left, const FScenoCableLabel& Right)
	{
		return Left.Label < Right.Label;
	});

	if (OutSummary.UnlabeledCount > 0)
	{
		OutSummary.Warnings.Add(FString::Printf(
			TEXT("%d cable(s) sans repere, non imprimes : leur etiquette serait muette sur le terrain"),
			OutSummary.UnlabeledCount));
	}

	if (OutLabels.IsEmpty())
	{
		OutError = OutSummary.CableCount > 0
			? TEXT("aucun cable etiquete a imprimer")
			: TEXT("projet sans cable");
		return false;
	}

	const int32 Copies = FMath::Max(1, Options.CopiesPerCable);
	ComputeGrid(Options, OutSummary.Columns, OutSummary.Rows);
	OutSummary.LabelCount = OutLabels.Num() * Copies;
	OutSummary.PageCount = ComputePageCount(OutSummary.LabelCount, Options);
	return true;
}
