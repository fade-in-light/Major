// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"

class FScenoDatabase;
class FScenoChangeBus;

/**
 * Undo/redo unifie : une transaction utilisateur = une entree.
 *
 * La pile ne rejoue pas des commandes mais applique les valeurs opposees du change set
 * (`OldValue` pour undo, `NewValue` pour redo), en une transaction. Chaque application publie un
 * nouveau change set (`Origin = UndoRedo`, nouvel identifiant) pour que toutes les vues suivent,
 * quelle que soit celle qui a declenche l'undo.
 */
class SCENODATA_API FScenoUndoStack
{
public:
	/** Limite memoire : au-dela, les transactions les plus anciennes sont oubliees. */
	static constexpr int32 MaxTransactions = 500;

	FScenoUndoStack(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	/** Empile une modification deja appliquee (vide la pile de redo). */
	void Record(const FScenoChangeSet& Applied);

	bool CanUndo() const { return UndoStack.Num() > 0; }
	bool CanRedo() const { return RedoStack.Num() > 0; }

	bool Undo(FString& OutError);
	bool Redo(FString& OutError);

	int32 NumUndo() const { return UndoStack.Num(); }
	int32 NumRedo() const { return RedoStack.Num(); }

	void Clear();

private:
	bool ApplyAndPublish(const FScenoChangeSet& Applied, bool bUseOldValues, FString& OutError);

	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	TArray<FScenoChangeSet> UndoStack;
	TArray<FScenoChangeSet> RedoStack;
};
