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
	/** Groupe nomme (E12) : entite a identifiant propre. */
	Group,
	/**
	 * Appartenance groupe/fixture : pas de colonne `id`, la cle est le couple.
	 * L'identifiant d'entite du change set s'ecrit `groupe|fixture`.
	 */
	GroupMember,
	/** Circuit electrique (E16) : entite a identifiant propre. */
	Circuit,
	/** Fiche de bibliotheque d'accessoires (E15). */
	Accessory,
	/**
	 * Emplacement d'accessoire d'une fixture (E15) : cle (fixture_id, slot), pas de colonne
	 * `id`. L'identifiant d'entite s'ecrit `fixture|slot`.
	 */
	FixtureAccessory,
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

/** Nature d'une modification, necessaire pour annuler un import (creation) ou une suppression. */
UENUM()
enum class EScenoEditOperation : uint8
{
	Update,
	Create,
	Delete,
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

	UPROPERTY()
	EScenoEditOperation Operation = EScenoEditOperation::Update;

	/**
	 * Valeurs completes d'une ligne creee, indexees par nom de champ logique.
	 * Elles permettent a l'undo de supprimer la ligne puis au redo de la reinserer.
	 */
	UPROPERTY()
	TMap<FName, FString> CreatedValues;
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

	void AddCreatedEntity(const FString& EntityId, TArray<FScenoFieldChange>&& InChanges,
		TMap<FName, FString>&& InCreatedValues)
	{
		FScenoEntityEdit& Edit = Entities.AddDefaulted_GetRef();
		Edit.EntityId = EntityId;
		Edit.Changes = MoveTemp(InChanges);
		Edit.Operation = EScenoEditOperation::Create;
		Edit.CreatedValues = MoveTemp(InCreatedValues);
	}

		/**
	 * Suppression : les valeurs de la ligne sont conservees, sinon l'undo ne pourrait pas la
	 * recreer (`MakeInverse` bascule l'operation en Create et rejoue `CreatedValues`).
	 */
	void AddRemovedEntity(const FString& EntityId, const TMap<FName, FString>& InRemovedValues)
	{
		FScenoEntityEdit& Edit = Entities.AddDefaulted_GetRef();
		Edit.EntityId = EntityId;
		Edit.Operation = EScenoEditOperation::Delete;
		Edit.CreatedValues = InRemovedValues;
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
			FScenoEntityEdit& InverseEdit = Inverse.Entities.Last();
			InverseEdit.CreatedValues = Edit.CreatedValues;
			InverseEdit.Operation = Edit.Operation == EScenoEditOperation::Create
				? EScenoEditOperation::Delete
				: (Edit.Operation == EScenoEditOperation::Delete
					? EScenoEditOperation::Create : EScenoEditOperation::Update);
		}
		return Inverse;
	}
};
