// Copyright Epic Games, Inc. All Rights Reserved.

#include "Layout/ScenoSheetEditor.h"

#include "Vector/ScenoDrawing.h"

namespace
{
	bool Overlaps(const FScenoVec2& AMin, const FScenoVec2& ASize, const FScenoVec2& BMin, const FScenoVec2& BSize)
	{
		return AMin.X < BMin.X + BSize.X && BMin.X < AMin.X + ASize.X
			&& AMin.Y < BMin.Y + BSize.Y && BMin.Y < AMin.Y + ASize.Y;
	}

	void PrintableArea(const FScenoSheet& Sheet, FScenoVec2& OutMin, FScenoVec2& OutSize)
	{
		const FScenoVec2 Paper = Sheet.PaperSizeMm();
		OutMin = FScenoVec2(Sheet.MarginMm, Sheet.MarginMm);
		OutSize = FScenoVec2(FMath::Max(0.0, Paper.X - 2.0 * Sheet.MarginMm),
			FMath::Max(0.0, Paper.Y - 2.0 * Sheet.MarginMm));
	}
}

double ScenoSheetEditor::SnapToGrid(double ValueMm, double GridMm)
{
	if (GridMm <= 0.0)
	{
		return ValueMm;
	}
	return FMath::RoundToDouble(ValueMm / GridMm) * GridMm;
}

bool ScenoSheetEditor::MoveViewport(FScenoSheet& Sheet, const FGuid& ViewportId,
	const FScenoVec2& NewMinMm, double GridMm, FString& OutError)
{
	FScenoViewport* Viewport = Sheet.FindViewport(ViewportId);
	if (Viewport == nullptr)
	{
		OutError = TEXT("viewport introuvable");
		return false;
	}

	FScenoVec2 PrintableMin;
	FScenoVec2 PrintableSize;
	PrintableArea(Sheet, PrintableMin, PrintableSize);

	const double MaxX = PrintableMin.X + FMath::Max(0.0, PrintableSize.X - Viewport->RectSizeMm.X);
	const double MaxY = PrintableMin.Y + FMath::Max(0.0, PrintableSize.Y - Viewport->RectSizeMm.Y);

	Viewport->RectMinMm.X = FMath::Clamp(SnapToGrid(NewMinMm.X, GridMm), PrintableMin.X, MaxX);
	Viewport->RectMinMm.Y = FMath::Clamp(SnapToGrid(NewMinMm.Y, GridMm), PrintableMin.Y, MaxY);
	return true;
}

bool ScenoSheetEditor::ResizeViewport(FScenoSheet& Sheet, const FGuid& ViewportId,
	const FScenoVec2& DeltaMm, double GridMm, double MinSizeMm, FString& OutError)
{
	FScenoViewport* Viewport = Sheet.FindViewport(ViewportId);
	if (Viewport == nullptr)
	{
		OutError = TEXT("viewport introuvable");
		return false;
	}

	FScenoVec2 PrintableMin;
	FScenoVec2 PrintableSize;
	PrintableArea(Sheet, PrintableMin, PrintableSize);

	const double MaxWidth = FMath::Max(MinSizeMm, PrintableMin.X + PrintableSize.X - Viewport->RectMinMm.X);
	const double MaxHeight = FMath::Max(MinSizeMm, PrintableMin.Y + PrintableSize.Y - Viewport->RectMinMm.Y);

	Viewport->RectSizeMm.X = FMath::Clamp(
		SnapToGrid(Viewport->RectSizeMm.X + DeltaMm.X, GridMm), MinSizeMm, MaxWidth);
	Viewport->RectSizeMm.Y = FMath::Clamp(
		SnapToGrid(Viewport->RectSizeMm.Y + DeltaMm.Y, GridMm), MinSizeMm, MaxHeight);
	return true;
}

bool ScenoSheetEditor::AddViewport(FScenoSheet& Sheet, const FGuid& DrawingViewId,
	const FString& Label, const FScenoVec2& RectMinMm, const FScenoVec2& RectSizeMm,
	double GridMm, FScenoViewport& OutViewport, FString& OutError)
{
	if (!DrawingViewId.IsValid())
	{
		OutError = TEXT("identifiant de vue 2D invalide");
		return false;
	}
	if (RectSizeMm.X <= 0.0 || RectSizeMm.Y <= 0.0)
	{
		OutError = TEXT("taille de viewport invalide");
		return false;
	}

	OutViewport = FScenoViewport();
	OutViewport.Id = FGuid::NewGuid();
	OutViewport.DrawingViewId = DrawingViewId;
	OutViewport.Label = Label;
	OutViewport.RectMinMm = FScenoVec2(SnapToGrid(RectMinMm.X, GridMm), SnapToGrid(RectMinMm.Y, GridMm));
	OutViewport.RectSizeMm = FScenoVec2(SnapToGrid(RectSizeMm.X, GridMm), SnapToGrid(RectSizeMm.Y, GridMm));

	if (OutViewport.RectSizeMm.X < GridMm || OutViewport.RectSizeMm.Y < GridMm)
	{
		OutError = TEXT("taille de viewport inferieure a la grille");
		return false;
	}

	FScenoVec2 PrintableMin;
	FScenoVec2 PrintableSize;
	PrintableArea(Sheet, PrintableMin, PrintableSize);
	if (OutViewport.RectMinMm.X < PrintableMin.X || OutViewport.RectMinMm.Y < PrintableMin.Y
		|| OutViewport.RectMinMm.X + OutViewport.RectSizeMm.X > PrintableMin.X + PrintableSize.X
		|| OutViewport.RectMinMm.Y + OutViewport.RectSizeMm.Y > PrintableMin.Y + PrintableSize.Y)
	{
		OutError = TEXT("viewport hors de la zone imprimable");
		return false;
	}

	Sheet.Viewports.Add(OutViewport);
	return true;
}

bool ScenoSheetEditor::ValidateSheet(const FScenoSheet& Sheet, TArray<FString>& OutWarnings)
{
	OutWarnings.Reset();

	FScenoVec2 PrintableMin;
	FScenoVec2 PrintableSize;
	PrintableArea(Sheet, PrintableMin, PrintableSize);

	if (PrintableSize.X <= 0.0 || PrintableSize.Y <= 0.0)
	{
		OutWarnings.Add(TEXT("marge superieure a la feuille"));
		return false;
	}

	bool bBlocking = false;
	double ViewportArea = 0.0;

	for (const FScenoViewport& Viewport : Sheet.Viewports)
	{
		if (!Viewport.IsValid())
		{
			OutWarnings.Add(TEXT("viewport de taille nulle"));
			bBlocking = true;
			continue;
		}

		if (Viewport.RectMinMm.X < PrintableMin.X || Viewport.RectMinMm.Y < PrintableMin.Y
			|| Viewport.RectMinMm.X + Viewport.RectSizeMm.X > PrintableMin.X + PrintableSize.X
			|| Viewport.RectMinMm.Y + Viewport.RectSizeMm.Y > PrintableMin.Y + PrintableSize.Y)
		{
			OutWarnings.Add(FString::Printf(TEXT("viewport %s hors zone imprimable"), *Viewport.Label));
			bBlocking = true;
		}

		ViewportArea += Viewport.RectSizeMm.X * Viewport.RectSizeMm.Y;

		for (const FScenoTitleBlock& TitleBlock : Sheet.TitleBlocks)
		{
			if (TitleBlock.IsValid() && Overlaps(Viewport.RectMinMm, Viewport.RectSizeMm,
				TitleBlock.RectMinMm, TitleBlock.RectSizeMm))
			{
				OutWarnings.Add(FString::Printf(TEXT("viewport %s recouvre le cartouche"), *Viewport.Label));
				bBlocking = true;
			}
		}
	}

	for (int32 First = 0; First < Sheet.Viewports.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Sheet.Viewports.Num(); ++Second)
		{
			const FScenoViewport& A = Sheet.Viewports[First];
			const FScenoViewport& B = Sheet.Viewports[Second];
			if (Overlaps(A.RectMinMm, A.RectSizeMm, B.RectMinMm, B.RectSizeMm))
			{
				OutWarnings.Add(FString::Printf(TEXT("viewports %s et %s se chevauchent"), *A.Label, *B.Label));
			}
		}
	}

	const double Density = ViewportArea / FMath::Max(1.0, PrintableSize.X * PrintableSize.Y);
	if (Density > 0.6)
	{
		OutWarnings.Add(FString::Printf(
			TEXT("densite %.0f %% > 60 %% : suggerer un decoupage en plusieurs feuilles"), Density * 100.0));
	}

	return !bBlocking;
}

double ScenoSheetEditor::FitScale(const FScenoDrawingView& View, const FScenoViewport& Viewport)
{
	if (View.PaperWidthMm <= 0.0 || View.PaperHeightMm <= 0.0)
	{
		return 1.0;
	}
	return FMath::Min(Viewport.RectSizeMm.X / View.PaperWidthMm, Viewport.RectSizeMm.Y / View.PaperHeightMm);
}
