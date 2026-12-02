// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/Commands.h"
#include "Framework/Commands/UICommandInfo.h"

/**
 * Commandes de l'application (E04) : elles portent a la fois l'entree de menu,
 * le raccourci et la regle d'activation. Une commande desactivee est grisee dans
 * les menus : c'est la meme regle qui decide des deux.
 *
 * Etat utilise par les regles : `FScenoAppContext` (projet ouvert, selection
 * non vide, historique disponible). Le contexte est mis a jour par la fenetre ou,
 * plus tard, par le noyau applicatif.
 */
struct SCENOAPP_API FScenoAppContext
{
	bool bProjectOpen = false;
	bool bHasSelection = false;
	bool bCanUndo = false;
	bool bCanRedo = false;
};

class SCENOAPP_API FScenoAppCommands : public TCommands<FScenoAppCommands>
{
public:
	FScenoAppCommands();

	virtual void RegisterCommands() override;

	/** Fichier */
	TSharedPtr<FUICommandInfo> NewProject;
	TSharedPtr<FUICommandInfo> OpenProject;
	TSharedPtr<FUICommandInfo> SaveProject;

	/** Edition */
	TSharedPtr<FUICommandInfo> Undo;
	TSharedPtr<FUICommandInfo> Redo;
	TSharedPtr<FUICommandInfo> DeleteSelection;

	/** Scene */
	TSharedPtr<FUICommandInfo> AddFixture;

	/** Affichage */
	TSharedPtr<FUICommandInfo> ToggleGrid;
	TSharedPtr<FUICommandInfo> ResetLayout;

	/** Aide */
	TSharedPtr<FUICommandInfo> About;
};

/**
 * Contexte partage par les regles d'activation. Fonctions libres plutot qu'un
 * singleton : les tests peuvent poser un contexte sans demarrer l'application.
 */
namespace ScenoAppContext
{
	SCENOAPP_API FScenoAppContext& Get();
	SCENOAPP_API void Set(const FScenoAppContext& NewContext);
	SCENOAPP_API void Reset();
}

/**
 * Remplit une liste de commandes avec les actions et leurs regles d'activation.
 * Les actions sont fournies par l'appelant pour que la liste reste testable sans
 * fenetre : `Sceno.App.Commands` verifie les regles, pas les effets.
 */
struct SCENOAPP_API FScenoAppActionSet
{
	TFunction<void()> NewProject;
	TFunction<void()> OpenProject;
	TFunction<void()> SaveProject;
	TFunction<void()> Undo;
	TFunction<void()> Redo;
	TFunction<void()> DeleteSelection;
	TFunction<void()> AddFixture;
	TFunction<void()> ToggleGrid;
	TFunction<void()> ResetLayout;
	TFunction<void()> About;
};

SCENOAPP_API void BindScenoAppCommands(const TSharedRef<FUICommandList>& CommandList,
	const FScenoAppActionSet& Actions);
