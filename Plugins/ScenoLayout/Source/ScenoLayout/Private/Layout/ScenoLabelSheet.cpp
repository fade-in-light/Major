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

	/** Largeur d'un caractere hors ASCII imprimable : `EscapePdf` l'ecrit comme un `?`. */
	constexpr int32 FallbackWidth = 556;

	/**
	 * Largeurs Helvetica standard (unites pour 1000) de l'espace a `~`, l'ordre ASCII.
	 * C'est la police du PDF (`/BaseFont /Helvetica`) : mesurer avec elle evite de decouvrir
	 * un debordement sur le papier.
	 */
	constexpr int32 HelveticaWidths[95] =
	{
		278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,
		556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,
		1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,
		667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,
		333, 556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,
		556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584,
	};

	int32 CharacterWidth(TCHAR Character)
	{
		if (Character < 32 || Character > 126)
		{
			return FallbackWidth;
		}
		return HelveticaWidths[Character - 32];
	}
}

const TArray<FScenoPaperChoice>& ScenoLabelSheet::PaperChoices()
{
	// Meme ordre que le combo du panneau : A4 en tete, A0 en fin, sans trou.
	static const TArray<FScenoPaperChoice> Choices =
	{
		{ EScenoPaperSize::A4, TEXT("A4") },
		{ EScenoPaperSize::A3, TEXT("A3") },
		{ EScenoPaperSize::A2, TEXT("A2") },
		{ EScenoPaperSize::A1, TEXT("A1") },
		{ EScenoPaperSize::A0, TEXT("A0") },
	};
	return Choices;
}

double ScenoLabelSheet::HeaderBandMm()
{
	return HeaderBand;
}

FScenoLabelCellMetrics ScenoLabelSheet::CellMetrics()
{
	return FScenoLabelCellMetrics();
}

double ScenoLabelSheet::UsableWidthMm(double CellWidthMm)
{
	return FMath::Max(10.0, CellWidthMm - 2.0 * CellMetrics().PaddingMm);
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

double ScenoLabelSheet::TextWidthMm(const FString& Text, double HeightMm)
{
	int32 Units = 0;
	for (const TCHAR Character : Text)
	{
		Units += CharacterWidth(Character);
	}
	return Units / 1000.0 * HeightMm;
}

double ScenoLabelSheet::FitFontSizeMm(const FString& Text, double MaxWidthMm,
	double PreferredMm, double MinHeightMm)
{
	if (MaxWidthMm <= 0.0 || PreferredMm <= 0.0)
	{
		return PreferredMm;
	}

	double Size = PreferredMm;
	while (Size > MinHeightMm && TextWidthMm(Text, Size) > MaxWidthMm)
	{
		Size -= 0.25;
	}
	return FMath::Max(MinHeightMm, Size);
}

FString ScenoLabelSheet::FitText(const FString& Text, double MaxWidthMm, double HeightMm)
{
	if (MaxWidthMm <= 0.0 || HeightMm <= 0.0 || TextWidthMm(Text, HeightMm) <= MaxWidthMm)
	{
		return Text;
	}

	const FString Ellipsis = TEXT("...");
	FString Trimmed = Text;
	while (!Trimmed.IsEmpty() && TextWidthMm(Trimmed + Ellipsis, HeightMm) > MaxWidthMm)
	{
		Trimmed.LeftChopInline(1);
	}
	Trimmed.TrimEndInline();
	return Trimmed.IsEmpty() ? Ellipsis : Trimmed + Ellipsis;
}

void ScenoLabelSheet::WrapText(const FString& Text, double MaxWidthMm, double HeightMm,
	int32 MaxLines, TArray<FString>& OutLines)
{
	OutLines.Reset();

	TArray<FString> Words;
	Text.TrimStartAndEnd().ParseIntoArray(Words, TEXT(" "), true);
	if (Words.Num() == 0)
	{
		return;
	}
	if (MaxLines == 1)
	{
		OutLines.Add(FitText(Text.TrimStartAndEnd(), MaxWidthMm, HeightMm));
		return;
	}

	FString Current;
	int32 WordIndex = 0;
	while (WordIndex < Words.Num())
	{
		const FString Candidate = Current.IsEmpty()
			? Words[WordIndex] : Current + TEXT(" ") + Words[WordIndex];
		// Un mot seul plus large que la cellule reste place : `FitText` le tronquera a l'ajout.
		if (Current.IsEmpty() || TextWidthMm(Candidate, HeightMm) <= MaxWidthMm)
		{
			Current = Candidate;
			++WordIndex;
			continue;
		}
		if (OutLines.Num() + 1 >= MaxLines)
		{
			break;
		}
		OutLines.Add(Current);
		Current.Reset();
	}

	FString Rest = Current;
	for (; WordIndex < Words.Num(); ++WordIndex)
	{
		Rest = Rest.IsEmpty() ? Words[WordIndex] : Rest + TEXT(" ") + Words[WordIndex];
	}
	if (!Rest.IsEmpty())
	{
		OutLines.Add(FitText(Rest, MaxWidthMm, HeightMm));
	}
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

	// Textes qui ne tiennent pas dans la cellule, meme repliees : compte, pour que l'appelant
	// le sache plutot que de decouvrir un nom coupe sur le papier. Memes metriques que le PDF.
	const double UsableWidth = UsableWidthMm(Options.LabelWidthMm);
	const double DetailSizeMm = CellMetrics().DetailSizeMm;
	auto Truncates = [UsableWidth, DetailSizeMm](const FString& Line, int32 MaxLines)
	{
		TArray<FString> Wrapped;
		WrapText(Line, UsableWidth, DetailSizeMm, MaxLines, Wrapped);
		return Wrapped.Num() > 0 && Wrapped.Last().EndsWith(TEXT("..."));
	};
	for (const FScenoCableLabel& Label : OutLabels)
	{
		TArray<FString> Lines;
		BuildCellLines(Label, Lines);
		const bool bTruncated = Truncates(Lines[1], 2) || Truncates(Lines[2], 2)
			|| Truncates(Lines[3], 1);
		OutSummary.TruncatedCount += bTruncated ? 1 : 0;
	}
	if (OutSummary.TruncatedCount > 0)
	{
		OutSummary.Warnings.Add(FString::Printf(
			TEXT("%d etiquette(s) avec un nom de type trop long : texte tronque"),
			OutSummary.TruncatedCount));
	}

	const int32 Copies = FMath::Max(1, Options.CopiesPerCable);
	ComputeGrid(Options, OutSummary.Columns, OutSummary.Rows);
	OutSummary.LabelCount = OutLabels.Num() * Copies;
	OutSummary.PageCount = ComputePageCount(OutSummary.LabelCount, Options);
	return true;
}
