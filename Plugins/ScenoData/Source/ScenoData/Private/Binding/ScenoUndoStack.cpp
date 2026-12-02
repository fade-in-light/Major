// Copyright Epic Games, Inc. All Rights Reserved.

#include "Binding/ScenoUndoStack.h"

#include "Binding/ScenoChangeBus.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoChangeApplier.h"
#include "ScenoDataLog.h"

FScenoUndoStack::FScenoUndoStack(FScenoDatabase& InDatabase, FScenoChangeBus& InBus)
	: Database(InDatabase)
	, Bus(InBus)
{
}

void FScenoUndoStack::Record(const FScenoChangeSet& Applied)
{
	if (bComposite)
	{
		PendingComposite.Add(Applied);
		return;
	}

	FEntry Entry;
	Entry.Sets.Add(Applied);
	UndoStack.Add(MoveTemp(Entry));
	RedoStack.Reset();

	while (UndoStack.Num() > MaxTransactions)
	{
		UndoStack.RemoveAt(0);
	}
}

void FScenoUndoStack::BeginComposite()
{
	bComposite = true;
}

void FScenoUndoStack::EndComposite()
{
	bComposite = false;
	if (PendingComposite.Num() == 0)
	{
		return;
	}

	FEntry Entry;
	Entry.Sets = MoveTemp(PendingComposite);
	PendingComposite.Reset();
	UndoStack.Add(MoveTemp(Entry));
	RedoStack.Reset();

	while (UndoStack.Num() > MaxTransactions)
	{
		UndoStack.RemoveAt(0);
	}
}

bool FScenoUndoStack::ApplyAndPublish(const FScenoChangeSet& Applied, bool bUseOldValues, FString& OutError)
{
	if (!ScenoChangeApplier::Apply(Database, Applied, bUseOldValues, OutError))
	{
		return false;
	}

	FScenoChangeSet Published = bUseOldValues
		? Applied.MakeInverse(EScenoChangeOrigin::UndoRedo)
		: Applied;
	Published.TransactionId = FGuid::NewGuid();
	Published.Origin = EScenoChangeOrigin::UndoRedo;

	Bus.Publish(Published);
	return true;
}

bool FScenoUndoStack::Undo(FString& OutError)
{
	if (UndoStack.Num() == 0)
	{
		OutError = TEXT("rien a annuler");
		return false;
	}

	const FEntry Applied = UndoStack.Last();
	// Ordre inverse de l'application : ce qui a ete cree en dernier disparait en premier.
	for (int32 Index = Applied.Sets.Num() - 1; Index >= 0; --Index)
	{
		if (!ApplyAndPublish(Applied.Sets[Index], true, OutError))
		{
			return false;
		}
	}

	UndoStack.Pop();
	RedoStack.Add(Applied);
	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] Undo (%d change set(s))"), Applied.Sets.Num());
	return true;
}

bool FScenoUndoStack::Redo(FString& OutError)
{
	if (RedoStack.Num() == 0)
	{
		OutError = TEXT("rien a refaire");
		return false;
	}

	const FEntry Applied = RedoStack.Last();
	for (const FScenoChangeSet& Set : Applied.Sets)
	{
		if (!ApplyAndPublish(Set, false, OutError))
		{
			return false;
		}
	}

	RedoStack.Pop();
	UndoStack.Add(Applied);
	return true;
}

void FScenoUndoStack::Clear()
{
	UndoStack.Reset();
	RedoStack.Reset();
	PendingComposite.Reset();
	bComposite = false;
}
