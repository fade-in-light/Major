// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateStyle.h"

/**
 * Jeu de style de la fenetre principale (E04).
 *
 * Aucune texture : le theme tient dans des brosses de couleur, pour que le module
 * reste sans contenu (CanContainContent = false) et demarre sans cuire d'assets.
 * Les cles sont des constantes : les tests les verifient, la fenetre les consomme.
 */
class SCENOAPP_API FScenoAppStyle : public FSlateStyleSet
{
public:
	FScenoAppStyle();
	virtual ~FScenoAppStyle() override;

	/** Nom du jeu de style ; distinct du GetStyleSetName() herite de FSlateStyleSet. */
	static const FName& GetStyleSetId();

	/** Idempotent : un second appel ne remplace pas le jeu de style en place. */
	static void Initialize();
	static void Shutdown();

	/** A n'appeler qu'apres Initialize (verifie par assertion). */
	static const FScenoAppStyle& Get();
	static bool IsInitialized();

	static const FName PanelBackgroundKey;
	static const FName PanelBorderKey;
	static const FName ToolbarBackgroundKey;
	static const FName AccentColorKey;
	static const FName TextColorKey;
	static const FName MutedTextColorKey;
};
