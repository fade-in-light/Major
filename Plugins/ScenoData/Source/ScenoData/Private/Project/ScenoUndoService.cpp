// Copyright Epic Games, Inc. All Rights Reserved.

#include "Project/ScenoUndoService.h"

#include "Db/ScenoDatabase.h"
#include "ScenoDataLog.h"

FScenoUndoService::FScenoUndoService() = default;

FScenoUndoService::~FScenoUndoService()
{
	Detach();
}

void FScenoUndoService::Attach(FScenoDatabase& Database)
{
	// Les commandes tiennent une reference sur la pile : on les detruit d'abord.
	Commands.Reset();
	Stack.Reset();

	Stack = MakeUnique<FScenoUndoStack>(Database, Bus);
	Commands = MakeUnique<FScenoFixtureCommands>(Database, Bus);
	Commands->SetUndoStack(Stack.Get());

	UE_LOG(LogScenoData, Display, TEXT("[ScenoUndo] service branche : historique remis a zero"));
}

void FScenoUndoService::Detach()
{
	if (!IsAttached())
	{
		return;
	}
	Commands.Reset();
	Stack.Reset();
	UE_LOG(LogScenoData, Display, TEXT("[ScenoUndo] service detache"));
}

bool FScenoUndoService::CanUndo() const
{
	return Stack.IsValid() && Stack->CanUndo();
}

bool FScenoUndoService::CanRedo() const
{
	return Stack.IsValid() && Stack->CanRedo();
}

int32 FScenoUndoService::NumUndo() const
{
	return Stack.IsValid() ? Stack->NumUndo() : 0;
}

int32 FScenoUndoService::NumRedo() const
{
	return Stack.IsValid() ? Stack->NumRedo() : 0;
}

FString FScenoUndoService::GetHistorySummary() const
{
	return FString::Printf(TEXT("undo=%d redo=%d"), NumUndo(), NumRedo());
}

bool FScenoUndoService::Undo(FString& OutError)
{
	OutError.Reset();
	if (!Stack.IsValid())
	{
		OutError = TEXT("aucun projet ouvert : rien a annuler");
		return false;
	}

	if (!Stack->Undo(OutError))
	{
		return false;
	}
	UE_LOG(LogScenoData, Display, TEXT("[ScenoUndo] annulation : %s"), *GetHistorySummary());
	return true;
}

bool FScenoUndoService::Redo(FString& OutError)
{
	OutError.Reset();
	if (!Stack.IsValid())
	{
		OutError = TEXT("aucun projet ouvert : rien a retablir");
		return false;
	}

	if (!Stack->Redo(OutError))
	{
		return false;
	}
	UE_LOG(LogScenoData, Display, TEXT("[ScenoUndo] retablissement : %s"), *GetHistorySummary());
	return true;
}

void FScenoUndoService::Clear()
{
	if (Stack.IsValid())
	{
		Stack->Clear();
		UE_LOG(LogScenoData, Display, TEXT("[ScenoUndo] historique efface"));
	}
}
