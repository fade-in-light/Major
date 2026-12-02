// Copyright Epic Games, Inc. All Rights Reserved.

#include "Binding/ScenoRenderThrottle.h"

FScenoRenderThrottle::FScenoRenderThrottle(FRefreshDelegate InRefresh)
	: RefreshDelegate(MoveTemp(InRefresh))
{
}

void FScenoRenderThrottle::Record(const FScenoChangeSet& ChangeSet)
{
	if (ChangeSet.Entities.Num() == 0)
	{
		return;
	}

	++Received;
	++PendingSets;

	// Un seul change set fusionne par type d'entite (une scene melange fixtures et calques).
	FScenoChangeSet* Target = nullptr;
	const int32 ExistingIndex = MergedOrder.IndexOfByKey(ChangeSet.Kind);
	if (ExistingIndex != INDEX_NONE)
	{
		Target = &Merged[ExistingIndex];
	}
	else
	{
		Target = &Merged.AddDefaulted_GetRef();
		Target->TransactionId = FGuid::NewGuid();
		Target->Kind = ChangeSet.Kind;
		Target->Origin = ChangeSet.Origin;
		Target->Revision = ChangeSet.Revision;
		MergedOrder.Add(ChangeSet.Kind);
	}

	for (const FScenoEntityEdit& Edit : ChangeSet.Entities)
	{
		FScenoEntityEdit* Entity = Target->Entities.FindByPredicate(
			[&Edit](const FScenoEntityEdit& Candidate) { return Candidate.EntityId == Edit.EntityId; });
		if (Entity == nullptr)
		{
			Entity = &Target->Entities.AddDefaulted_GetRef();
			Entity->EntityId = Edit.EntityId;
		}

		for (const FScenoFieldChange& Change : Edit.Changes)
		{
			// Ancienne valeur du premier change set, nouvelle valeur du dernier : rien n'est perdu.
			FScenoFieldChange* Existing = Entity->Changes.FindByPredicate(
				[&Change](const FScenoFieldChange& Candidate) { return Candidate.Field == Change.Field; });
			if (Existing != nullptr)
			{
				Existing->NewValue = Change.NewValue;
			}
			else
			{
				Entity->Changes.Add(Change);
			}
		}
	}

	Target->Revision = ChangeSet.Revision;
}

bool FScenoRenderThrottle::Tick(uint64 FrameNumber)
{
	if (PendingSets == 0)
	{
		LastFlushedFrame = FrameNumber;
		bHasFlushed = true;
		return false;
	}

	// Une seule mise a jour par frame : ce qui arrive apres le rafraichissement attend la suivante.
	if (bHasFlushed && FrameNumber == LastFlushedFrame)
	{
		return false;
	}

	Refresh();
	LastFlushedFrame = FrameNumber;
	bHasFlushed = true;
	return true;
}

void FScenoRenderThrottle::Flush()
{
	if (PendingSets > 0)
	{
		Refresh();
	}
}

void FScenoRenderThrottle::Refresh()
{
	FScenoRefreshBatch Batch;
	Batch.ChangeSets = MoveTemp(Merged);
	Batch.NumReceived = PendingSets;

	Merged.Reset();
	MergedOrder.Reset();
	PendingSets = 0;

	++Flushes;
	EntitiesRefreshed += Batch.NumEntities();

	if (RefreshDelegate != nullptr)
	{
		RefreshDelegate(Batch);
	}
}
