// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"

class AActor;
class FScenoChangeBus;
class FScenoDatabase;

/**
 * Cache memoire des fixtures et rebranchement des vues.
 *
 * Le cache est alimente une fois depuis SQLite puis entretenu par les change sets du bus :
 * aucune vue ne relit la base pour un deplacement ou un changement d'adresse. Les acteurs
 * enregistres par `BindActor` suivent la position publiee ; les autres champs restent
 * disponibles pour le listing et le patch.
 */
class SCENODATA_API FScenoFixtureCache
{
public:
	explicit FScenoFixtureCache(FScenoDatabase& InDatabase);

	int32 Reload(const FString& ProjectId);

	/** Met a jour le cache depuis un change set (insertion, modification ou suppression). */
	void ApplyChangeSet(const FScenoChangeSet& ChangeSet);

	const FScenoFixture* Find(const FString& FixtureId) const;
	const TMap<FString, FScenoFixture>& GetAll() const { return Fixtures; }
	int32 Num() const { return Fixtures.Num(); }
	void Clear();

	/** Abonne le cache au flux global ; le handle est rendu pour un desabonnement explicite. */
	FDelegateHandle AttachToBus(FScenoChangeBus& InBus);
	void DetachFromBus();

	/** Lie un acteur a une fixture : il suivra les changements de position et d'orientation. */
	void BindActor(const FString& FixtureId, AActor* Actor);
	void UnbindActor(const FString& FixtureId);

private:
	void ApplyToActor(const FString& FixtureId, const FScenoFixture& Fixture);

	TUniquePtr<FScenoFixtureRepo> Repo;
	FScenoChangeBus* Bus = nullptr;
	FDelegateHandle BusHandle;
	TMap<FString, FScenoFixture> Fixtures;
	TMap<FString, TWeakObjectPtr<AActor>> BoundActors;
};
