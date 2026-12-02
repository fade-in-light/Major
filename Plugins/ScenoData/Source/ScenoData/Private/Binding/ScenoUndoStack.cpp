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
	UndoStack.Add(Applied);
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

	const FScenoChangeSet Applied = UndoStack.Last();
	if (!ApplyAndPublish(Applied, true, OutError))
	{
		return false;
	}

	UndoStack.Pop();
	RedoStack.Add(Applied);
	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] Undo %s (%d entites)"),
		*Applied.TransactionId.ToString(EGuidFormats::Digits), Applied.NumEntities());
	return true;
}

bool FScenoUndoStack::Redo(FString& OutError)
{
	if (RedoStack.Num() == 0)
	{
		OutError = TEXT("rien a refaire");
		return false;
	}

	const FScenoChangeSet Applied = RedoStack.Last();
	if (!ApplyAndPublish(Applied, false, OutError))
	{
		return false;
	}

	RedoStack.Pop();
	UndoStack.Add(Applied);
	return true;
}

void FScenoUndoStack::Clear()
{
	UndoStack.Reset();
	RedoStack.Reset();
}
