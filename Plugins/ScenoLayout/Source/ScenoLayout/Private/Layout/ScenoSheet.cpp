// Copyright Epic Games, Inc. All Rights Reserved.

#include "Layout/ScenoSheet.h"
#include "Layout/ScenoLayoutExport.h"

#include "Misc/Guid.h"
#include "Misc/SecureHash.h"
#include "Repo/ScenoProjectRepo.h"

FScenoVec2 ScenoLayoutPaper::SizeMm(EScenoPaperSize Size, bool bLandscape)
{
	double Width = 0.0;
	double Height = 0.0;
	switch (Size)
	{
	case EScenoPaperSize::A4: Width = 210.0; Height = 297.0; break;
	case EScenoPaperSize::A3: Width = 297.0; Height = 420.0; break;
	case EScenoPaperSize::A2: Width = 420.0; Height = 594.0; break;
	case EScenoPaperSize::A1: Width = 594.0; Height = 841.0; break;
	case EScenoPaperSize::A0: Width = 841.0; Height = 1189.0; break;
	default: Width = 297.0; Height = 420.0; break;
	}
	if (bLandscape)
	{
		Swap(Width, Height);
	}
	return FScenoVec2(Width, Height);
}

FString ScenoLayoutPaper::Name(EScenoPaperSize Size)
{
	switch (Size)
	{
	case EScenoPaperSize::A4: return TEXT("A4");
	case EScenoPaperSize::A3: return TEXT("A3");
	case EScenoPaperSize::A2: return TEXT("A2");
	case EScenoPaperSize::A1: return TEXT("A1");
	case EScenoPaperSize::A0: return TEXT("A0");
	default: return TEXT("A3");
	}
}

FScenoSheet* FScenoSheetDocument::AddSheet(const FString& Name, EScenoPaperSize Paper, bool bLandscape)
{
	FScenoSheet& Sheet = SheetsData.AddDefaulted_GetRef();
	Sheet.Id = FGuid::NewGuid();
	Sheet.Name = Name;
	Sheet.Paper = Paper;
	Sheet.bLandscape = bLandscape;
	return &Sheet;
}

FScenoSheet* FScenoSheetDocument::FindSheet(const FGuid& SheetId)
{
	return SheetsData.FindByPredicate([&](const FScenoSheet& Sheet) { return Sheet.Id == SheetId; });
}

FScenoLayoutRevision FScenoSheetDocument::MakeRevision(int32 PageCount, const FString& Author,
	const FString& Hash, const FString& Notes)
{
	FScenoLayoutRevision Revision;
	Revision.Label = ScenoLayoutExport::RevisionLabel(HistoryData.Num() + 1);
	Revision.Date = FDateTime::Now();
	Revision.Author = Author.IsEmpty() ? TEXT("ScenoSuite") : Author;
	Revision.PageCount = PageCount;
	Revision.Hash = Hash;
	Revision.Notes = Notes;
	HistoryData.Add(Revision);
	return Revision;
}

FString ScenoLayoutExport::RevisionLabel(int32 Number)
{
	return FString::Printf(TEXT("R%02d"), FMath::Max(1, Number));
}

bool ScenoLayoutExport::FillTitleBlock(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Revision, FScenoTitleBlock& InOutTitleBlock, FString& OutError)
{
	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	if (!Projects.GetById(ProjectId, Project))
	{
		OutError = FString::Printf(TEXT("projet introuvable : %s"), *ProjectId);
		return false;
	}

	InOutTitleBlock.ProjectName = Project.Name;
	InOutTitleBlock.Date = FDateTime::Now();
	if (!Revision.IsEmpty())
	{
		InOutTitleBlock.Revision = Revision;
	}
	return true;
}

FScenoRevisionDiff DiffRevisions(const FScenoLayoutRevision& Before, const FScenoLayoutRevision& After)
{
	FScenoRevisionDiff Diff;
	Diff.PagesBefore = Before.PageCount;
	Diff.PagesAfter = After.PageCount;

	TSet<FString> BeforeSet(Before.Listing);
	TSet<FString> AfterSet(After.Listing);

	for (const FString& Line : After.Listing)
	{
		if (!BeforeSet.Contains(Line))
		{
			Diff.Added.Add(Line);
		}
	}
	for (const FString& Line : Before.Listing)
	{
		if (!AfterSet.Contains(Line))
		{
			Diff.Removed.Add(Line);
		}
	}

	Diff.bIdentical = Diff.Added.Num() == 0 && Diff.Removed.Num() == 0;
	return Diff;
}

bool RecordRevision(FScenoSheetDocument& Document, FScenoDatabase& Database, const FString& ProjectId,
	const FString& Author, const FString& Notes, FScenoLayoutRevision& OutRevision, FString& OutError)
{
	constexpr TCHAR Separator = TEXT(';');

	TArray<FString> Listing;
	ScenoLayoutExport::BuildListingLines(Database, ProjectId, Separator, Listing);
	if (Listing.Num() == 0)
	{
		OutError = TEXT("listing vide : projet introuvable ou sans donnee");
		return false;
	}

	FString Joined;
	for (const FString& Line : Listing)
	{
		Joined += Line + TEXT("\n");
	}

	const FString Hash = FMD5::HashAnsiString(*Joined);
	const int32 Pages = Document.NumSheets();

	OutRevision = Document.MakeRevision(Pages, Author, Hash, Notes);
	OutRevision.Listing = Listing;
	Document.History().Last() = OutRevision;
	return true;
}
