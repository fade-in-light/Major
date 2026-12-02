// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Verrou de fichier d'une archive `.sceno` (E05).
 *
 * Un fichier `<archive>.sceno.lock` porte le pid, la session et l'horodatage du
 * detenteur. Un second detenteur est refuse tant que le verrou existe et n'est pas
 * orphelin :
 *  - verrou d'un autre processus vivant : refuse ;
 *  - verrou du meme processus mais d'une autre session : refuse (deux fenetres) ;
 *  - verrou sans processus vivant (pid disparu) ou plus vieux que `StaleAfterSeconds` : repris.
 *
 * C'est un verrou **consultatif** : il protege contre deux instances de ScenoSuite, pas
 * contre un outil tiers qui ecrirait l'archive sans le consulter. Il ne remplace pas une
 * sauvegarde atomique, deja assuree par l'ecriture via fichier temporaire puis renommage.
 */
class SCENODATA_API FScenoProjectLock
{
public:
	FScenoProjectLock();
	~FScenoProjectLock();

	FScenoProjectLock(const FScenoProjectLock&) = delete;
	FScenoProjectLock& operator=(const FScenoProjectLock&) = delete;

	/** Au-dela de cette duree, un verrou est considere orphelin meme si le pid repond. */
	static int32 StaleAfterSeconds();

	/** `<archive>.lock`. */
	static FString LockPathFor(const FString& ArchivePath);

	/** Contenu du verrou, pour les messages et le diagnostic (vide si absent). */
	static FString Describe(const FString& ArchivePath);

	/** Prend le verrou ; refuse si un autre detenteur vit encore. */
	bool Acquire(const FString& ArchivePath, FString& OutError);

	/** Relache le verrou s'il est bien le notre. Sans effet sinon. */
	void Release();

	bool IsHeld() const { return !HeldArchive.IsEmpty(); }
	const FString& GetHeldArchive() const { return HeldArchive; }

	/** Identifiant de cette session, ecrit dans le verrou. */
	const FString& GetSessionId() const { return SessionId; }

private:
	bool IsOwnLockFile(const FString& LockPath) const;

	FString HeldArchive;
	FString SessionId;
};
