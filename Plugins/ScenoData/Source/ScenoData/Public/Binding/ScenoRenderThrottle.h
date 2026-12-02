// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"

/**
 * Ce qu'une vue recoit apres regroupement : les change sets recus depuis la frame precedente,
 * fusionnes par entite (un seul lot, quel que soit le nombre de publications).
 */
struct FScenoRefreshBatch
{
	/** Un change set fusionne par type d'entite present dans la frame. */
	TArray<FScenoChangeSet> ChangeSets;

	/** Nombre de change sets du bus absorbes dans ce lot. */
	int32 NumReceived = 0;

	int32 NumEntities() const
	{
		int32 Count = 0;
		for (const FScenoChangeSet& ChangeSet : ChangeSets)
		{
			Count += ChangeSet.NumEntities();
		}
		return Count;
	}

	int32 NumSets() const { return ChangeSets.Num(); }
};

/**
 * Debounce de rendu : plusieurs change sets dans la meme frame = un seul rafraichissement.
 *
 * Une vue s'abonne au bus et transmet chaque change set a `Record`. `Tick`, appele une fois par
 * frame (typiquement depuis le `Tick` de l'acteur ou de l'outil), regroupe tout ce qui est arrive
 * depuis la frame precedente et appelle le rafraichissement **une seule fois**.
 *
 * La fusion est faite par entite : les champs d'une meme entite sont regroupes (ancienne valeur du
 * premier change set, nouvelle valeur du dernier), donc aucune modification intermediaire n'est
 * perdue et la vue n'applique chaque entite qu'une fois.
 */
class SCENODATA_API FScenoRenderThrottle
{
public:
	using FRefreshDelegate = TFunction<void(const FScenoRefreshBatch&)>;

	/** Le rafraichissement est appele au plus une fois par frame. */
	explicit FScenoRenderThrottle(FRefreshDelegate InRefresh = FRefreshDelegate());

	void SetRefreshDelegate(FRefreshDelegate InRefresh) { RefreshDelegate = MoveTemp(InRefresh); }

	/** Accumule un change set du bus (ne rafraichit rien). */
	void Record(const FScenoChangeSet& ChangeSet);

	/**
	 * A appeler une fois par frame.
	 * @return true si un rafraichissement a eu lieu.
	 */
	bool Tick(uint64 FrameNumber);

	/** Force le rafraichissement des modifications en attente (fermeture d'une vue). */
	void Flush();

	/** Change sets recus et pas encore rafraichis. */
	int32 NumPending() const { return PendingSets; }
	int32 NumReceived() const { return Received; }
	int32 NumFlushes() const { return Flushes; }
	int32 NumEntitiesRefreshed() const { return EntitiesRefreshed; }

private:
	void Refresh();

	FRefreshDelegate RefreshDelegate;

	/** Change sets fusionnes, un par type d'entite, dans l'ordre d'arrivee des types. */
	TArray<FScenoChangeSet> Merged;
	TArray<EScenoEntityKind> MergedOrder;

	uint64 LastFlushedFrame = 0;
	bool bHasFlushed = false;

	int32 PendingSets = 0;

	int32 Received = 0;
	int32 Flushes = 0;
	int32 EntitiesRefreshed = 0;
};
