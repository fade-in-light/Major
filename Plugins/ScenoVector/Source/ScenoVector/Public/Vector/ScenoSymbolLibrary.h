// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vector/ScenoVecTypes.h"

/** Symbole 2D normalise : primitives locales en millimetres pour un point d'insertion au centre. */
struct SCENOVECTOR_API FScenoSymbol
{
	FString Id;
	double WidthMm = 8.0;
	double HeightMm = 8.0;
	/** Point d'insertion exprime dans le repere local (le centre du symbole). */
	FScenoVec2 InsertionPoint = FScenoVec2(0.0, 0.0);
	TArray<FScenoDrawPrimitive> Primitives;
};

/**
 * Bibliotheque de symboles chargee depuis des SVG (`Content/Symbols/*.svg`).
 *
 * Les symboles sont a l'echelle papier fixe : un projecteur mesure toujours 8 mm sur la feuille,
 * quelle que soit l'echelle du plan. Seuls `line`, `polyline`, `polygon`, `rect` et `circle` sont
 * lus ; les courbes sont approchees par des polylignes.
 */
class SCENOVECTOR_API FScenoSymbolLibrary
{
public:
	bool LoadFromDirectory(const FString& Directory, FString& OutError);
	bool LoadFromPlugin(FString& OutError);
	bool LoadSvg(const FString& Id, const FString& SvgText, FString& OutError);

	const FScenoSymbol* Find(const FString& Id) const { return Symbols.Find(Id); }
	int32 Num() const { return Symbols.Num(); }
	TArray<FString> GetIds() const;

	/** Chemin du dossier des symboles du plugin (vide si le plugin est introuvable). */
	static FString GetPluginSymbolsDirectory();

private:
	TMap<FString, FScenoSymbol> Symbols;
};

/** Insere un symbole dans une vue (position papier, rotation) et son etiquette DMX. */
SCENOVECTOR_API void ScenoInsertSymbol(FScenoDrawingView& View, const FScenoSymbol& Symbol,
	const FScenoVec2& PositionMm, double RotationDeg, const FString& Label, double LabelHeightMm = 2.0);
