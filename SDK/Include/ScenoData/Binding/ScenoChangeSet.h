// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include "ScenoChangeSet.generated.h"

/** Entite touchee par un change set. */
UENUM()
enum class EScenoEntityKind : uint8
{
	Project,
	Layer,
	FixtureType,
	Fixture,
	Cable,
	InventoryItem,
};

/** Vue a l'origine de la modification : sert au diagnostic et aux regles anti-boucle. */
UENUM()
enum class EScenoChangeOrigin : uint8
{
	Viewport3D,
	Patch,
	Listing,
	Plan2D,
	Import,
	UndoRedo,
	System,
};

/** Un champ modifie, valeurs serialisees (les vues les relisent sans SQL). */
USTRUCT()
struct SCENODATA_API FScenoFieldChange
{
	GENERATED_BODY()

	UPROPERTY()
	FName Field;

	UPROPERTY()
	FString OldValue;

	UPROPERTY()
	FString NewValue;

	FScenoFieldChange() = default;

	FScenoFieldChange(FName InField, const FString& InOldValue, const FString& InNewValue)
		: Field(InField)
		, OldValue(InOldValue)
		, NewValue(InNewValue)
	{
	}
};

/** Les champs modifies d'une entite, dans un change set agrege. */
USTRUCT()
struct SCENODATA_API FScenoEntityEdit
{
	GENERATED_BODY()

	UPROPERTY()
	FString EntityId;

	UPROPERTY()
	TArray<FScenoFieldChange> Changes;
};

/**
 * Modification publiee sur le bus : une transaction, un type d'entite, une ou plusieurs entites.
 *
 * `TransactionId` identifie la transaction utilisateur : le bus ignore toute republication du meme
 * identifiant (regle anti-boucle). `Entities` est l'unique representation des changements (un import
 * publie un seul change set avec 50 entites).
 */
USTRUCT()
struct SCENODATA_API FScenoChangeSet
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid TransactionId;

	UPROPERTY()
	EScenoEntityKind Kind = EScenoEntityKind::Fixture;

	UPROPERTY()
	EScenoChangeOrigin Origin = EScenoChangeOrigin::System;

	UPROPERTY()
	TArray<FScenoEntityEdit> Entities;

	/** Revision de l'entite apres ecriture (verrou optimiste). */
	UPROPERTY()
	int32 Revision = 0;

	static FScenoChangeSet Make(EScenoChangeOrigin InOrigin, EScenoEntityKind InKind, int32 InRevision = 0)
	{
		FScenoChangeSet ChangeSet;
		ChangeSet.TransactionId = FGuid::NewGuid();
		ChangeSet.Origin = InOrigin;
		ChangeSet.Kind = InKind;
		ChangeSet.Revision = InRevision;
		return ChangeSet;
	}

	void AddEntity(const FString& EntityId, TArray<FScenoFieldChange>&& InChanges)
	{
		FScenoEntityEdit& Edit = Entities.AddDefaulted_GetRef();
		Edit.EntityId = EntityId;
		Edit.Changes = MoveTemp(InChanges);
	}

	int32 NumEntities() const { return Entities.Num(); }
	bool IsValid() const { return TransactionId.IsValid() && Entities.Num() > 0; }

	/** Version miroir (valeurs echangees) : c'est le change set publie par un undo. */
	FScenoChangeSet MakeInverse(EScenoChangeOrigin InverseOrigin) const
	{
		FScenoChangeSet Inverse = Make(InverseOrigin, Kind, Revision);
		for (const FScenoEntityEdit& Edit : Entities)
		{
			TArray<FScenoFieldChange> Swapped;
			Swapped.Reserve(Edit.Changes.Num());
			for (const FScenoFieldChange& Change : Edit.Changes)
			{
				Swapped.Add(FScenoFieldChange(Change.Field, Change.NewValue, Change.OldValue));
			}
			Inverse.AddEntity(Edit.EntityId, MoveTemp(Swapped));
		}
		return Inverse;
	}
};
