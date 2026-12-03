// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoCollaborationRepo.h"

class FScenoDatabase;

/**
 * Collaboration multi-utilisateur (T11).
 *
 * La base du projet reste la source de verite : chaque poste y ecrit sa presence, prend des
 * verrous consultatifs sur les entites qu'il edite et journalise ses modifications. Il n'y a
 * pas de serveur : le partage se fait par la base du projet (dossier partage, archive `.sceno`
 * ou snapshot), ce qui suffit a detecter les collisions sans infrastructure.
 *
 * Trois garanties, et rien de plus :
 *  - presence : un pair vu il y a moins de `PresenceTimeoutSeconds` est actif, au-dela il est
 *    ignore puis purge ;
 *  - verrou consultatif par entite, avec bail : un verrou expire ne bloque plus et peut etre
 *    repris, un pair disparu sans quitter ne bloque donc rien ;
 *  - conflit : une modification dont la `BaseRevision` ne correspond plus a la revision
 *    courante est refusee et journalisee dans `collab_conflict`, sans jamais ecraser la base.
 *
 * L'application d'une modification acceptee est volontairement limitee aux deplacements de
 * fixtures : c'est le cas ou deux personnes se marchent dessus en pratique. Les autres types
 * sont journalises et marques appliques sans ecriture, la resolution restant manuelle.
 */
namespace ScenoCollaboration
{
	/** Format de la charge utile d'un deplacement de fixture. */
	SCENODATA_API const TCHAR* PayloadFormat();

	/** Delai sans battement au-dela duquel un pair n'est plus considere present. */
	constexpr int32 PresenceTimeoutSeconds = 90;

	/** Bail par defaut d'un verrou, en secondes. */
	constexpr int32 DefaultLockLeaseSeconds = 600;

	/** `fixture`, `layer`, `cable`, `circuit` ou `type`. */
	SCENODATA_API bool IsSupportedEntityKind(const FString& EntityKind);

	// --- Presence ---------------------------------------------------------

	/**
	 * Rejoint la scene sous `DisplayName`.
	 *
	 * Un pair actif du meme nom est reutilise (meme identifiant) : rouvrir l'editeur ne laisse
	 * pas de doublon dans la liste des presents.
	 */
	SCENODATA_API bool JoinPeer(FScenoDatabase& Database, const FString& ProjectId,
		const FString& DisplayName, FScenoPeer& OutPeer, FString& OutError);

	/** Battement de presence ; refuse un pair inconnu. */
	SCENODATA_API bool RefreshPeer(FScenoDatabase& Database, const FString& PeerId, FString& OutError);

	/** Quitte la scene : libere ses verrous puis supprime sa ligne de presence. */
	SCENODATA_API bool LeavePeer(FScenoDatabase& Database, const FString& PeerId, FString& OutError);

	/** Pairs vus depuis moins de `PresenceTimeoutSeconds` (`NowUnix` = 0 : heure courante). */
	SCENODATA_API int32 ListActivePeers(FScenoDatabase& Database, const FString& ProjectId,
		TArray<FScenoPeer>& OutPeers, int64 NowUnix = 0);

	/** Supprime les pairs trop anciens et leurs verrous ; renvoie le nombre purgue. */
	SCENODATA_API int32 PrunePeers(FScenoDatabase& Database, const FString& ProjectId,
		int64 NowUnix = 0);

	// --- Verrous ----------------------------------------------------------

	/**
	 * Prend (ou renouvelle) le verrou d'une entite.
	 *
	 * @param LeaseSeconds bail ; 0 ou negatif prend `DefaultLockLeaseSeconds`.
	 * @return `Locked` avec `OutLock` rempli si un autre pair le detient encore.
	 */
	SCENODATA_API EScenoCollabResult AcquireLock(FScenoDatabase& Database, const FString& ProjectId,
		const FString& EntityKind, const FString& EntityId, const FString& PeerId,
		int32 LeaseSeconds, FScenoEntityLock& OutLock, FString& OutError);

	/** @return `Denied` si le verrou appartient a un autre pair, `NotFound` s'il n'existe pas. */
	SCENODATA_API EScenoCollabResult ReleaseLock(FScenoDatabase& Database,
		const FString& EntityKind, const FString& EntityId, const FString& PeerId, FString& OutError);

	SCENODATA_API int32 ListLocks(FScenoDatabase& Database, const FString& ProjectId,
		TArray<FScenoEntityLock>& OutLocks);

	/** Libere les verrous dont le bail est echoui (`NowUnix` explicite pour les tests). */
	SCENODATA_API int32 ReleaseExpiredLocks(FScenoDatabase& Database, int64 NowUnix,
		TArray<FScenoEntityLock>& OutReleased);

	// --- Journal et conflits ---------------------------------------------

	/**
	 * Journalise une modification d'un pair.
	 *
	 * @param BaseRevision revision lue par le pair avant sa modification.
	 * @param Payload charge utile JSON (`MakeFixtureMovePayload`), vide si rien a appliquer.
	 * @return `Locked` si l'entite appartient a un autre pair, `Conflict` si la base a avance
	 *         (le conflit est alors enregistre et rien n'est applique).
	 */
	SCENODATA_API EScenoCollabResult RecordChange(FScenoDatabase& Database, const FString& ProjectId,
		const FString& PeerId, const FString& EntityKind, const FString& EntityId,
		const FString& Op, int32 BaseRevision, const FString& Payload, FScenoChange& OutChange,
		FString& OutError);

	SCENODATA_API int32 ListChanges(FScenoDatabase& Database, const FString& ProjectId,
		int64 SinceSeq, TArray<FScenoChange>& OutChanges);

	/**
	 * Applique une modification acceptee.
	 *
	 * Seules les fixtures portent une charge utile appliquee (position et rotation), et
	 * l'ecriture se fait avec verrou optimiste : si la ligne a avance depuis `BaseRevision`,
	 * un conflit est enregistre et la fixture reste intacte.
	 */
	SCENODATA_API EScenoCollabResult ApplyChange(FScenoDatabase& Database, FScenoChange& InOutChange,
		FString& OutError);

	SCENODATA_API int32 ListConflicts(FScenoDatabase& Database, const FString& ProjectId,
		TArray<FScenoConflict>& OutConflicts, bool bIncludeResolved = false);

	/** Marque un conflit traite (`Resolution` non vide) ; ne modifie aucune entite. */
	SCENODATA_API bool ResolveConflict(FScenoDatabase& Database, int64 Seq,
		const FString& Resolution, FString& OutError);

	// --- Charge utile -----------------------------------------------------

	SCENODATA_API bool MakeFixtureMovePayload(const FVector& Location, const FRotator& Rotation,
		FString& OutPayload);

	SCENODATA_API const TCHAR* ChangeStateLabel(EScenoChangeState State);
}
