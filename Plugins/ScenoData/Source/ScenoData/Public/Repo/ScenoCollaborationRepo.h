// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;

/** Resultat d'une operation de collaboration. */
enum class EScenoCollabResult : uint8
{
	Ok,
	/** L'entite, le pair ou le conflit n'existe pas. */
	NotFound,
	/** L'entite est verrouillee par un autre pair. */
	Locked,
	/** Le demandeur n'est pas le detenteur du verrou. */
	Denied,
	/** La revision de base ne correspond plus a la revision courante. */
	Conflict,
	Error,
};

/** Etat d'une entree du journal. */
enum class EScenoChangeState : uint8
{
	/** Refusee : l'entite a avance depuis la revision de base. */
	Conflict = 0,
	/** Acceptee, pas encore appliquee. */
	Pending = 1,
	/** Appliquee a la base. */
	Applied = 2,
};

/** Un utilisateur connecte a la scene (ligne `collab_peer`). */
struct SCENODATA_API FScenoPeer
{
	FString Id;
	FString ProjectId;
	FString DisplayName;
	/** Identifiant de session du poste ; deux fenetres du meme utilisateur ont deux sessions. */
	FString SessionId;
	/** Couleur d'affichage `#RRGGBB`, stable pour la duree de la session. */
	FString Color;
	int64 JoinedAt = 0;
	int64 LastSeen = 0;
};

/** Verrou consultatif d'une entite (ligne `collab_lock`). */
struct SCENODATA_API FScenoEntityLock
{
	/** `fixture`, `layer`, `cable`, `circuit` ou `type`. */
	FString EntityKind;
	FString EntityId;
	FString ProjectId;
	FString OwnerId;
	int64 AcquiredAt = 0;
	int64 ExpiresAt = 0;
};

/** Entree du journal des modifications (ligne `collab_change`). */
struct SCENODATA_API FScenoChange
{
	int64 Seq = 0;
	FString ProjectId;
	FString PeerId;
	FString EntityKind;
	FString EntityId;
	/** `move`, `update`, `create`, `delete`... libre, journalise tel quel. */
	FString Op;
	int32 BaseRevision = 0;
	int32 Revision = 0;
	EScenoChangeState State = EScenoChangeState::Pending;
	/** Charge utile JSON optionnelle ; vide = changement seulement journalise. */
	FString Payload;
	int64 CreatedAt = 0;
};

/** Conflit detecte (ligne `collab_conflict`). */
struct SCENODATA_API FScenoConflict
{
	int64 Seq = 0;
	FString ProjectId;
	FString PeerId;
	FString EntityKind;
	FString EntityId;
	int32 BaseRevision = 0;
	int32 CurrentRevision = 0;
	int64 CreatedAt = 0;
	/** Vide tant que le conflit n'est pas traite. */
	FString Resolution;

	bool IsResolved() const { return !Resolution.IsEmpty(); }
};

/**
 * Persistance de la collaboration (T11).
 *
 * Aucune decision ici : le repository lit et ecrit les quatre tables `collab_*`, la politique
 * (delai de presence, duree de bail, detection de conflit) est dans `ScenoCollaboration`.
 */
class SCENODATA_API FScenoCollaborationRepo
{
public:
	explicit FScenoCollaborationRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	// Presence
	bool InsertPeer(FScenoPeer& InOutPeer);
	bool TouchPeer(const FString& PeerId, int64 LastSeen);
	bool DeletePeer(const FString& PeerId);
	bool GetPeer(const FString& PeerId, FScenoPeer& OutPeer);
	/** Pairs dont `last_seen` est superieur ou egal a `MinLastSeen`. */
	int32 ListPeers(const FString& ProjectId, int64 MinLastSeen, TArray<FScenoPeer>& OutPeers);
	int32 DeletePeersBefore(const FString& ProjectId, int64 Cutoff, TArray<FString>& OutRemovedIds);

	// Verrous
	bool InsertLock(const FScenoEntityLock& Lock);
	bool UpdateLockExpiry(const FString& EntityKind, const FString& EntityId, const FString& OwnerId,
		int64 ExpiresAt);
	bool GetLock(const FString& EntityKind, const FString& EntityId, FScenoEntityLock& OutLock);
	/** Supprime le verrou si `OwnerId` le detient ; `OwnerId` vide force la suppression. */
	bool DeleteLock(const FString& EntityKind, const FString& EntityId, const FString& OwnerId);
	int32 ListLocks(const FString& ProjectId, TArray<FScenoEntityLock>& OutLocks);
	int32 DeleteLocksBefore(int64 Now, TArray<FScenoEntityLock>& OutRemoved);

	// Journal
	bool InsertChange(FScenoChange& InOutChange);
	int32 ListChanges(const FString& ProjectId, int64 SinceSeq, TArray<FScenoChange>& OutChanges);
	bool SetChangeState(int64 Seq, EScenoChangeState State);

	// Conflits
	bool InsertConflict(FScenoConflict& InOutConflict);
	int32 ListConflicts(const FString& ProjectId, TArray<FScenoConflict>& OutConflicts,
		bool bIncludeResolved);
	bool SetConflictResolution(int64 Seq, const FString& Resolution);

	/**
	 * Revision courante d'une entite.
	 *
	 * @return NotFound si la ligne n'existe pas (0 est alors la revision de base d'une creation),
	 *         Error si le type d'entite n'est pas connu.
	 */
	EScenoCollabResult GetEntityRevision(const FString& ProjectId, const FString& EntityKind,
		const FString& EntityId, int32& OutRevision);

private:
	FScenoDatabase& Database;
};
