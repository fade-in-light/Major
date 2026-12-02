// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;
class FSQLitePreparedStatement;

/**
 * Acces aux fixtures et a leurs types (patch DMX, placement).
 *
 * `InsertBatch` importe une liste complete dans une seule transaction avec une requete preparee
 * reutilisee : en cas d'erreur, aucune fixture n'est ecrite.
 */
class SCENODATA_API FScenoFixtureRepo
{
public:
	explicit FScenoFixtureRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	bool Insert(FScenoFixture& InOutFixture);

	/** @param OutInserted nombre de fixtures ecrites (0 si la transaction a ete annulee). */
	bool InsertBatch(TArray<FScenoFixture>& InOutFixtures, int32& OutInserted);

	bool Update(const FScenoFixture& Fixture);

	/**
	 * Ecriture avec verrou optimiste : `WHERE id = ? AND revision = ?`.
	 * @param OutRevision revision de la ligne apres ecriture (inchangee en cas d'echec).
	 */
	EScenoWriteResult UpdateOptimistic(const FScenoFixture& Fixture, int32& OutRevision);

	bool GetById(const FString& Id, FScenoFixture& OutFixture);
	bool Delete(const FString& Id);

	int32 ListByProject(const FString& ProjectId, TArray<FScenoFixture>& OutFixtures);
	int32 ListByLayer(const FString& LayerId, TArray<FScenoFixture>& OutFixtures);
	int32 CountByProject(const FString& ProjectId);

	/** Fixtures adressees sur un canal : couverture du patch (index idx_fixture_patch). */
	int32 CountAtAddress(int32 Universe, int32 Address);

	/** Fixtures d'un projet sur un canal, en excluant une fixture (validation de doublon). */
	int32 CountAtAddressInProject(const FString& ProjectId, int32 Universe, int32 Address,
		const FString& ExcludeFixtureId = FString());

	bool UpsertType(const FScenoFixtureType& Type);
	bool GetType(const FString& Id, FScenoFixtureType& OutType);
	int32 CountTypes();

private:
	static void BindFixture(FSQLitePreparedStatement& Statement, const FScenoFixture& Fixture);
	static FScenoFixture ReadFixture(const FSQLitePreparedStatement& Statement);

	FScenoDatabase& Database;
};
