// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;

/**
 * Transaction SQLite RAII.
 *
 * `BEGIN IMMEDIATE` prend le verrou d'ecriture tout de suite : deux ecrivains ne peuvent pas
 * s'intercaler. La destruction sans `Commit()` annule (rollback), donc une sortie anticipee ne
 * laisse jamais de donnees partielles.
 */
class SCENODATA_API FScenoTransaction
{
public:
	explicit FScenoTransaction(FScenoDatabase& InDatabase);
	~FScenoTransaction();

	FScenoTransaction(const FScenoTransaction&) = delete;
	FScenoTransaction& operator=(const FScenoTransaction&) = delete;

	bool IsActive() const { return bActive; }

	/** Valide la transaction. @return false et laisse un message dans GetError() en cas d'echec. */
	bool Commit();

	/** Annule la transaction (sans effet si elle est deja terminee). */
	void Rollback();

	const FString& GetError() const { return Error; }

private:
	FScenoDatabase* Database = nullptr;
	bool bActive = false;
	FString Error;
};
