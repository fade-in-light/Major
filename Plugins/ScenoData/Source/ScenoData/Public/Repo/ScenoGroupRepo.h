// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/**
 * Groupes nommes de fixtures (E12).
 *
 * Un groupe est une **selection nommee** : appartenance multiple, orthogonale au calque
 * (appartenance unique). Ajouter deux fois la meme fixture a un groupe ne cree pas de
 * doublon (cle primaire composite) ; supprimer un groupe supprime ses appartenances.
 */
class SCENODATA_API FScenoGroupRepo
{
public:
	explicit FScenoGroupRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	bool Create(FScenoGroup& InOutGroup);
	bool Update(const FScenoGroup& Group);
	bool GetById(const FString& Id, FScenoGroup& OutGroup);
	/** Supprime le groupe **et** ses appartenances. */
	bool Delete(const FString& Id);
	TArray<FScenoGroup> ListByProject(const FString& ProjectId);

	/** Idempotent : rejoindre un groupe deja rejoint ne fait rien. */
	bool AddMember(const FString& GroupId, const FString& FixtureId);
	bool RemoveMember(const FString& GroupId, const FString& FixtureId);
	bool IsMember(const FString& GroupId, const FString& FixtureId);
	TArray<FString> ListMembers(const FString& GroupId);
	int32 CountMembers(const FString& GroupId);

	/** Retire une fixture de tous les groupes (suppression d'une fixture). */
	int32 RemoveMembershipsForFixture(const FString& FixtureId);

private:
	FScenoDatabase& Database;
};
