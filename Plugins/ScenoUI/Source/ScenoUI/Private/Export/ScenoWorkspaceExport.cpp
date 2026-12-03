// Copyright Epic Games, Inc. All Rights Reserved.

#include "Export/ScenoWorkspaceExport.h"

#include "Db/ScenoDatabase.h"
#include "Export/ScenoSceneJson.h"
#include "HAL/FileManager.h"
#include "Layout/ScenoLayoutExport.h"
#include "Layout/ScenoSheetEditor.h"
#include "Misc/Paths.h"
#include "Vector/ScenoDrawing.h"

namespace
{
	/** Cartouche par defaut : en bas a droite de la feuille, marge de 10 mm. */
	void AddDefaultTitleBlock(FScenoSheet& Sheet)
	{
		const FScenoVec2 Paper = Sheet.PaperSizeMm();
		FScenoTitleBlock TitleBlock;
		TitleBlock.RectSizeMm = FScenoVec2(FMath::Min(180.0, Paper.X - 20.0), 70.0);
		TitleBlock.RectMinMm = FScenoVec2(Paper.X - TitleBlock.RectSizeMm.X - 10.0,
			Paper.Y - TitleBlock.RectSizeMm.Y - 10.0);
		Sheet.TitleBlocks.Add(TitleBlock);
	}

	/** Feuille A3 de secours quand le document du Layout est vide : un export reste possible. */
	void EnsurePrintableSheets(FScenoSheetDocument& Document, const FString& ProjectId,
		FScenoDatabase& Database, FString& Error)
	{
		if (Document.NumSheets() == 0)
		{
			FScenoSheet* Sheet = Document.AddSheet(TEXT("Plan"), EScenoPaperSize::A3, true);
			if (Sheet != nullptr)
			{
				FScenoViewport Viewport;
				ScenoSheetEditor::AddViewport(*Sheet, FGuid::NewGuid(), TEXT("Vue generale"),
					FScenoVec2(20.0, 20.0), FScenoVec2(260.0, 160.0), 5.0, Viewport, Error);
				AddDefaultTitleBlock(*Sheet);
			}
		}

		for (FScenoSheet& Sheet : Document.Sheets())
		{
			if (Sheet.TitleBlocks.Num() == 0)
			{
				AddDefaultTitleBlock(Sheet);
			}
			for (FScenoTitleBlock& TitleBlock : Sheet.TitleBlocks)
			{
				ScenoLayoutExport::FillTitleBlock(Database, ProjectId, TEXT("R01"), TitleBlock, Error);
			}
		}
	}
}

bool ScenoWorkspaceExport::Run(FScenoDatabase& Database, const FString& ProjectId,
	const FScenoSheetDocument& Document, const FScenoExportRequest& Request,
	FScenoExportResult& OutResult, FString& OutError)
{
	OutResult = FScenoExportResult();
	OutError.Reset();

	FString Directory = Request.Directory.TrimStartAndEnd();
	if (Directory.IsEmpty())
	{
		Directory = FPaths::ProjectSavedDir() / TEXT("ScenoExports");
	}
	Directory = FPaths::ConvertRelativePathToFull(Directory);
	// `MakeDirectory` rend vrai quand le chemin existe deja : un fichier porte ce nom n'est pas un
	// dossier de sortie, et l'export doit le dire plutot que d'echouer fichier par fichier.
	if (!IFileManager::Get().MakeDirectory(*Directory, true) || !IFileManager::Get().DirectoryExists(*Directory))
	{
		OutError = FString::Printf(TEXT("Export impossible : dossier %s."), *Directory);
		return false;
	}
	OutResult.Directory = Directory;

	FString Error;

	if (Request.bJson)
	{
		const FString Path = Directory / TEXT("scene.json");
		if (ScenoSceneJson::WriteFile(Database, ProjectId, Path, Error))
		{
			OutResult.Written.Add(Path);
		}
		else
		{
			OutResult.Errors.Add(FString::Printf(TEXT("JSON : %s"), *Error));
		}
	}
	if (Request.bEquipment)
	{
		const FString Path = Directory / TEXT("materiel.csv");
		if (ScenoLayoutExport::WriteCsvEquipment(Database, ProjectId, Path, Request.Separator, Error))
		{
			OutResult.Written.Add(Path);
		}
		else
		{
			OutResult.Errors.Add(FString::Printf(TEXT("CSV materiel : %s"), *Error));
		}
	}
	if (Request.bPatch)
	{
		const FString Path = Directory / TEXT("patch.csv");
		if (ScenoLayoutExport::WriteCsvPatch(Database, ProjectId, Path, Request.Separator, Error))
		{
			OutResult.Written.Add(Path);
		}
		else
		{
			OutResult.Errors.Add(FString::Printf(TEXT("CSV patch : %s"), *Error));
		}
	}
	if (Request.bCabling)
	{
		const FString Path = Directory / TEXT("cablage.csv");
		if (ScenoLayoutExport::WriteCsvCabling(Database, ProjectId, Path, Request.Separator, Error))
		{
			OutResult.Written.Add(Path);
		}
		else
		{
			OutResult.Errors.Add(FString::Printf(TEXT("CSV cablage : %s"), *Error));
		}
	}
	if (Request.bPdf)
	{
		FScenoDrawing Drawing;
		const FScenoDrawingView* DefaultView = nullptr;
		FString DrawingError;
		if (Drawing.LoadSceneFromDatabase(Database, ProjectId, DrawingError))
		{
			const FScenoProjectionSettings Settings;
			DefaultView = Drawing.GetView(Settings, DrawingError);
		}

		FScenoSheetDocument ExportDocument = Document;
		EnsurePrintableSheets(ExportDocument, ProjectId, Database, Error);

		const FString Path = Directory / TEXT("plan.pdf");
		if (ScenoLayoutExport::WriteDossierPdf(ExportDocument,
			[DefaultView](const FGuid&) -> const FScenoDrawingView* { return DefaultView; }, Path, Error))
		{
			OutResult.Written.Add(Path);
		}
		else
		{
			OutResult.Errors.Add(FString::Printf(TEXT("PDF : %s"), *Error));
		}
	}
	if (Request.bLabels)
	{
		const FString Path = Directory / TEXT("etiquettes.pdf");
		FScenoLabelSheetSummary LabelSummary;
		if (ScenoLayoutExport::WriteLabelSheetPdf(Database, ProjectId, Path, Request.LabelOptions,
			LabelSummary, Error))
		{
			OutResult.Written.Add(FString::Printf(TEXT("%s (%d etiquette(s), %d page(s))"), *Path,
				LabelSummary.LabelCount, LabelSummary.PageCount));
			OutResult.Warnings.Append(LabelSummary.Warnings);
		}
		else if (LabelSummary.CableCount == LabelSummary.UnlabeledCount)
		{
			// Projet sans repere : ce n'est pas une panne, il faut d'abord cabler puis etiqueter.
			OutResult.Warnings.Add(FString::Printf(TEXT("planche d'etiquettes non ecrite : %s"), *Error));
		}
		else
		{
			OutResult.Errors.Add(FString::Printf(TEXT("Planche d'etiquettes : %s"), *Error));
		}
	}

	return true;
}
