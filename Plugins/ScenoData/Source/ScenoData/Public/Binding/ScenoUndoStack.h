// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"

class FScenoDatabase;
class FScenoChangeBus;

/**
 * Undo/redo unifie : une transaction utilisateur = une entree.
 *
 * Une entree contient un ou plusieurs change sets : un import publie un change set par calque
 * cree plus celui des fixtures, mais doit s'annuler d'un seul Ctrl+Z. Entre
 * `BeginComposite` et `EndComposite`, les enregistrements s'accumulent dans la meme entree.
 *
 * La pile ne rejoue pas des commandes mais applique les valeurs opposees du change set
 * (`OldValue` pour undo, `NewValue` pour redo), en une transaction par change set. Chaque
 * application publie un nouveau change set (`Origin = UndoRedo`, nouvel identifiant) pour que
 * toutes les vues suivent, quelle que soit celle qui a declenche l'undo.
 */
class SCENODATA_API FScenoUndoStack
{
public:
	/** Limite memoire : au-dela, les transactions les plus anciennes sont oubliees. */
	static constexpr int32 MaxTransactions = 500;

	FScenoUndoStack(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	/** Empile une modification deja appliquee (vide la pile de redo). */
	void Record(const FScenoChangeSet& Applied);

	/** Ouvre une entree unique : tout ce qui est enregistre jusqu'a `EndComposite` s'annule ensemble. */
	void BeginComposite();
	/** Ferme l'entree ; sans enregistrement, ne cree rien. */
	void EndComposite();
	bool IsCompositeOpen() const { return bComposite; }

	bool CanUndo() const { return UndoStack.Num() > 0; }
	bool CanRedo() const { return RedoStack.Num() > 0; }

	bool Undo(FString& OutError);
	bool Redo(FString& OutError);

	int32 NumUndo() const { return UndoStack.Num(); }
	int32 NumRedo() const { return RedoStack.Num(); }

	/** Nombre de change sets dans la derniere entree d'undo (diagnostic). */
	int32 NumSetsInLastUndo() const { return UndoStack.Num() > 0 ? UndoStack.Last().Sets.Num() : 0; }

	void Clear();

private:
	struct FEntry
	{
		TArray<FScenoChangeSet> Sets;
	};

	bool ApplyAndPublish(const FScenoChangeSet& Applied, bool bUseOldValues, FString& OutError);

	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	TArray<FEntry> UndoStack;
	TArray<FEntry> RedoStack;
	TArray<FScenoChangeSet> PendingComposite;
	bool bComposite = false;
};
