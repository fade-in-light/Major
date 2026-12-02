// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoCommand.h"
#include "Binding/ScenoUndoStack.h"

class FScenoDatabase;

/**
 * Undo/redo global d'une session (E06).
 *
 * Un seul service par application, branche sur la base du projet ouvert :
 *  - `Attach` cree la pile et les commandes metier pour cette base, historique a zero ;
 *  - `Detach` (fermeture de projet) coupe tout : aucun historique ne survit a un changement
 *    de projet, ce qui evite d'annuler une action dans une autre base ;
 *  - `GetFixtureCommands()` est l'unique porte d'ecriture des vues : les commandes valident,
 *    ecrivent, publient le change set et empilent la transaction.
 *
 * `Undo`/`Redo` appliquent les valeurs opposees en base et republient un change set
 * `Origin = UndoRedo`, donc toutes les vues suivent, quelle que soit celle qui a declenche.
 */
class SCENODATA_API FScenoUndoService
{
public:
	FScenoUndoService();
	~FScenoUndoService();

	FScenoUndoService(const FScenoUndoService&) = delete;
	FScenoUndoService& operator=(const FScenoUndoService&) = delete;

	/** Branche sur la base du projet ; remet l'historique a zero. */
	void Attach(FScenoDatabase& Database);
	void Detach();

	bool IsAttached() const { return Stack.IsValid(); }

	bool CanUndo() const;
	bool CanRedo() const;
	int32 NumUndo() const;
	int32 NumRedo() const;

	/** "undo=3 redo=1" : etat lisible pour la barre de statut et les logs. */
	FString GetHistorySummary() const;

	bool Undo(FString& OutError);
	bool Redo(FString& OutError);
	void Clear();

	/** nullptr si le service n'est pas branche. */
	FScenoFixtureCommands* GetFixtureCommands() { return Commands.Get(); }
	FScenoChangeBus& GetBus() { return Bus; }

private:
	FScenoChangeBus Bus;
	TUniquePtr<FScenoUndoStack> Stack;
	TUniquePtr<FScenoFixtureCommands> Commands;
};
