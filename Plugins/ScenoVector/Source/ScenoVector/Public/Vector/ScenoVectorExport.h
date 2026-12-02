// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vector/ScenoVecTypes.h"

/**
 * Export vectoriel.
 *
 * Les coordonnees papier sont en millimetres, Y vers le haut. Le SVG inverse Y (standard) ; le PDF
 * convertit en points (1 pt = 25,4 / 72 mm) et garde Y vers le haut.
 */
namespace ScenoVectorExport
{
	SCENOVECTOR_API double MmToPoints(double Mm);

	SCENOVECTOR_API bool WriteSvg(const FScenoDrawingView& View, const FString& Path, FString& OutError);
	SCENOVECTOR_API bool WritePdf(const FScenoDrawingView& View, const FString& Path, FString& OutError);
}
