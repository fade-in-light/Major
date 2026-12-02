// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/ScenoSheet.h"
#include "Vector/ScenoVecTypes.h"

struct FScenoDrawingView;

/**
 * Operations de l'editeur de feuilles, independantes de Slate.
 *
 * L'interface (palette, zoom, poignees) s'appuie sur ces fonctions pures : magnetisme de grille,
 * deplacement et redimensionnement bornes aux marges, verification de densite et de chevauchement.
 * C'est ce qui rend l'editeur testable sans lancer l'UI.
 */
namespace ScenoSheetEditor
{
	SCENOLAYOUT_API double SnapToGrid(double ValueMm, double GridMm);

	/** Deplace un viewport (coordonnees aimantees, bornees dans la zone imprimable). */
	SCENOLAYOUT_API bool MoveViewport(FScenoSheet& Sheet, const FGuid& ViewportId,
		const FScenoVec2& NewMinMm, double GridMm, FString& OutError);

	/** Redimensionne un viewport (taille minimale, aimantation, borne a la zone imprimable). */
	SCENOLAYOUT_API bool ResizeViewport(FScenoSheet& Sheet, const FGuid& ViewportId,
		const FScenoVec2& DeltaMm, double GridMm, double MinSizeMm, FString& OutError);

	/** Ajoute un viewport ancre sur la grille, dans la zone imprimable. */
	SCENOLAYOUT_API bool AddViewport(FScenoSheet& Sheet, const FGuid& DrawingViewId,
		const FString& Label, const FScenoVec2& RectMinMm, const FScenoVec2& RectSizeMm,
		double GridMm, FScenoViewport& OutViewport, FString& OutError);

	/**
	 * Verifie une feuille : viewports hors zone imprimable ou invalides (bloquant), chevauchement
	 * du cartouche (bloquant), chevauchement de viewports et densite > 60 % (avertissements).
	 */
	SCENOLAYOUT_API bool ValidateSheet(const FScenoSheet& Sheet, TArray<FString>& OutWarnings);

	/** Echelle d'adaptation d'une vue 2D dans un viewport (1 = taille papier de la vue). */
	SCENOLAYOUT_API double FitScale(const FScenoDrawingView& View, const FScenoViewport& Viewport);
}
