// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoChangeApplier.h"

#include "ScenoUnits.h"

#include "Db/ScenoDatabase.h"
#include "Db/ScenoTransaction.h"

namespace
{
	struct FTableInfo
	{
		const TCHAR* Table = nullptr;
		bool bHasRevision = false;
	};

	/**
	 * Appartenance groupe/fixture : pas de colonne `id`, la cle est (group_id, fixture_id).
	 * L'identifiant d'entite s'ecrit `groupe|fixture`.
	 */
	bool ApplyMembership(FScenoDatabase& Database, const FScenoChangeSet& ChangeSet,
		bool bUseOldValues, FString& OutError)
	{
		FScenoTransaction Transaction(Database);
		if (!Transaction.IsActive())
		{
			OutError = Transaction.GetError();
			return false;
		}

		for (const FScenoEntityEdit& Edit : ChangeSet.Entities)
		{
			FString GroupId;
			FString FixtureId;
			if (!Edit.EntityId.Split(TEXT("|"), &GroupId, &FixtureId) || FixtureId.IsEmpty())
			{
				OutError = FString::Printf(
					TEXT("appartenance invalide (groupe|fixture attendu) : %s"), *Edit.EntityId);
				Transaction.Rollback();
				return false;
			}

			// Meme inversion que pour une ligne : annuler une creation la supprime, annuler une
			// suppression la recree.
			const bool bCreate = bUseOldValues
				? Edit.Operation == EScenoEditOperation::Delete
				: Edit.Operation == EScenoEditOperation::Create;

			const FString Sql = bCreate
				? FString(TEXT("INSERT OR IGNORE INTO fixture_group_member (group_id, fixture_id) ")
					TEXT("VALUES (:group, :fixture);"))
				: FString(TEXT("DELETE FROM fixture_group_member WHERE group_id = :group AND fixture_id = :fixture;"));

			FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
			if (!Statement.IsValid())
			{
				OutError = Database.GetLastError();
				Transaction.Rollback();
				return false;
			}
			Statement.SetBindingValueByName(TEXT(":group"), GroupId);
			Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
			if (!Statement.Execute())
			{
				OutError = FString::Printf(TEXT("appartenance non appliquee : %s"), *Edit.EntityId);
				Transaction.Rollback();
				return false;
			}
		}

		if (!Transaction.Commit())
		{
			OutError = Transaction.GetError();
			return false;
		}
		return true;
	}

	/**
	 * Emplacement d'accessoire : cle (fixture_id, slot). L'identifiant d'entite s'ecrit
	 * `fixture|slot`, comme une appartenance de groupe.
	 */
	bool ApplyFixtureAccessory(FScenoDatabase& Database, const FScenoChangeSet& ChangeSet,
		bool bUseOldValues, FString& OutError)
	{
		FScenoTransaction Transaction(Database);
		if (!Transaction.IsActive())
		{
			OutError = Transaction.GetError();
			return false;
		}

		for (const FScenoEntityEdit& Edit : ChangeSet.Entities)
		{
			FString FixtureId;
			FString SlotText;
			if (!Edit.EntityId.Split(TEXT("|"), &FixtureId, &SlotText) || SlotText.IsEmpty())
			{
				OutError = FString::Printf(
					TEXT("emplacement invalide (fixture|slot attendu) : %s"), *Edit.EntityId);
				Transaction.Rollback();
				return false;
			}

			const bool bCreate = bUseOldValues
				? Edit.Operation == EScenoEditOperation::Delete
				: Edit.Operation == EScenoEditOperation::Create;

			// La valeur de l'accessoire vient des valeurs de creation : c'est ce qui permet de
			// reposer le bon accessoire au redo, sans relire l'etat courant.
			const FString* AccessoryValue = Edit.CreatedValues.Find(FName(TEXT("accessory_id")));
			const FString AccessoryId = AccessoryValue != nullptr ? *AccessoryValue : FString();

			const FString Sql = bCreate
				? FString(TEXT("INSERT OR REPLACE INTO fixture_accessory (fixture_id, slot, accessory_id) ")
					TEXT("VALUES (:fixture, :slot, :accessory);"))
				: FString(TEXT("DELETE FROM fixture_accessory WHERE fixture_id = :fixture AND slot = :slot;"));

			FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
			if (!Statement.IsValid())
			{
				OutError = Database.GetLastError();
				Transaction.Rollback();
				return false;
			}
			Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
			Statement.SetBindingValueByName(TEXT(":slot"), FCString::Atoi(*SlotText));
			if (bCreate)
			{
				Statement.SetBindingValueByName(TEXT(":accessory"), AccessoryId);
			}
			if (!Statement.Execute())
			{
				OutError = FString::Printf(TEXT("emplacement non applique : %s"), *Edit.EntityId);
				Transaction.Rollback();
				return false;
			}
		}

		if (!Transaction.Commit())
		{
			OutError = Transaction.GetError();
			return false;
		}
		return true;
	}

	bool GetTableInfo(EScenoEntityKind Kind, FTableInfo& OutInfo)
	{
		switch (Kind)
		{
		case EScenoEntityKind::Fixture:
			OutInfo = { TEXT("fixture"), true };
			return true;
		case EScenoEntityKind::Layer:
			OutInfo = { TEXT("layer"), true };
			return true;
		case EScenoEntityKind::Cable:
			OutInfo = { TEXT("cable"), true };
			return true;
		case EScenoEntityKind::InventoryItem:
			OutInfo = { TEXT("inventory_item"), true };
			return true;
		case EScenoEntityKind::Project:
			OutInfo = { TEXT("project"), false };
			return true;
		case EScenoEntityKind::FixtureType:
			OutInfo = { TEXT("fixture_type"), false };
			return true;
		case EScenoEntityKind::Group:
			OutInfo = { TEXT("fixture_group"), true };
			return true;
		case EScenoEntityKind::GroupMember:
			// Pas de table a identifiant unique : traite a part dans Apply.
			return false;
		case EScenoEntityKind::Accessory:
			OutInfo = { TEXT("accessory"), true };
			return true;
		case EScenoEntityKind::Circuit:
			OutInfo = { TEXT("circuit"), true };
			return true;
		case EScenoEntityKind::FixtureAccessory:
			// Cle (fixture_id, slot) : traite a part dans Apply.
			return false;
		}
		return false;
	}

	/** Colonne physique et nature de la valeur ; liste blanche, jamais de SQL construit a l'aveugle. */
	bool GetColumnInfo(EScenoEntityKind Kind, FName Field, const TCHAR*& OutColumn, bool& bOutNumeric)
	{
		bOutNumeric = false;

		struct FColumn
		{
			const TCHAR* Name;
			bool bNumeric;
		};

		const FColumn* Found = nullptr;
		switch (Kind)
		{
		case EScenoEntityKind::Fixture:
		{
			static const TMap<FName, FColumn> Columns = {
				// project_id n'est jamais modifie par une commande, mais il figure dans les
				// valeurs de creation : sans lui, le redo d'un import ne peut pas reinserer.
				{ TEXT("project_id"), { TEXT("project_id"), false } },
				{ TEXT("universe"), { TEXT("universe"), true } },
				{ TEXT("address"), { TEXT("address"), true } },
				{ TEXT("pos_x"), { TEXT("pos_x"), true } },
				{ TEXT("pos_y"), { TEXT("pos_y"), true } },
				{ TEXT("pos_z"), { TEXT("pos_z"), true } },
				{ TEXT("rot_pitch"), { TEXT("rot_pitch"), true } },
				{ TEXT("rot_yaw"), { TEXT("rot_yaw"), true } },
				{ TEXT("rot_roll"), { TEXT("rot_roll"), true } },
				{ TEXT("layer_id"), { TEXT("layer_id"), false } },
				{ TEXT("type_id"), { TEXT("type_id"), false } },
				{ TEXT("dmx_mode"), { TEXT("dmx_mode"), false } },
				{ TEXT("circuit_id"), { TEXT("circuit_id"), false } },
				{ TEXT("meta_json"), { TEXT("meta_json"), false } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::Layer:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("project_id"), { TEXT("project_id"), false } },
				{ TEXT("name"), { TEXT("name"), false } },
				{ TEXT("visible"), { TEXT("visible"), true } },
				{ TEXT("sort_order"), { TEXT("sort_order"), true } },
				{ TEXT("color"), { TEXT("color"), false } },
				{ TEXT("locked"), { TEXT("locked"), true } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::Group:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("project_id"), { TEXT("project_id"), false } },
				{ TEXT("name"), { TEXT("name"), false } },
				{ TEXT("sort_order"), { TEXT("sort_order"), true } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::Accessory:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("project_id"), { TEXT("project_id"), false } },
				{ TEXT("kind"), { TEXT("kind"), false } },
				{ TEXT("name"), { TEXT("name"), false } },
				{ TEXT("reference"), { TEXT("reference"), false } },
				{ TEXT("transmission"), { TEXT("transmission"), true } },
				{ TEXT("mired_shift"), { TEXT("mired_shift"), true } },
				{ TEXT("angle_degrees"), { TEXT("angle_degrees"), true } },
				{ TEXT("image"), { TEXT("image"), false } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::Circuit:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("project_id"), { TEXT("project_id"), false } },
				{ TEXT("name"), { TEXT("name"), false } },
				{ TEXT("phase"), { TEXT("phase"), false } },
				{ TEXT("voltage"), { TEXT("voltage"), true } },
				{ TEXT("breaker_amps"), { TEXT("breaker_amps"), true } },
				{ TEXT("cos_phi"), { TEXT("cos_phi"), true } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::Cable:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("project_id"), { TEXT("project_id"), false } },
				{ TEXT("from_fixture"), { TEXT("from_fixture"), false } },
				{ TEXT("to_fixture"), { TEXT("to_fixture"), false } },
				{ TEXT("connector"), { TEXT("connector"), false } },
				{ TEXT("length_m"), { TEXT("length_m"), true } },
				{ TEXT("notes"), { TEXT("notes"), false } },
				// Etiquette terrain (P1) : sans elle, le retablissement d'un cable supprime
				// perdrait son repere et le redo d'une creation echouerait.
				{ TEXT("label"), { TEXT("label"), false } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::InventoryItem:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("project_id"), { TEXT("project_id"), false } },
				{ TEXT("type_id"), { TEXT("type_id"), false } },
				{ TEXT("quantity"), { TEXT("quantity"), true } },
				{ TEXT("owner"), { TEXT("owner"), false } },
				{ TEXT("daily_rate"), { TEXT("daily_rate"), true } },
				{ TEXT("condition"), { TEXT("condition"), false } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::Project:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("name"), { TEXT("name"), false } },
			};
			Found = Columns.Find(Field);
			break;
		}
		case EScenoEntityKind::FixtureType:
		{
			static const TMap<FName, FColumn> Columns = {
				{ TEXT("name"), { TEXT("name"), false } },
				{ TEXT("manufacturer"), { TEXT("manufacturer"), false } },
				{ TEXT("footprint"), { TEXT("footprint"), true } },
				{ TEXT("modes_json"), { TEXT("modes_json"), false } },
			};
			Found = Columns.Find(Field);
			break;
		}
		}

		if (Found == nullptr)
		{
			return false;
		}

		OutColumn = Found->Name;
		bOutNumeric = Found->bNumeric;
		return true;
	}

	/**
	 * Valeur numerique telle qu'elle doit etre ecrite en base : les positions de
	 * fixture passent des centimetres memoire (acteur, cache, change set) aux metres
	 * persistes. C'est le seul point qui ecrit la base, donc le seul a convertir.
	 */
	double ToDatabaseValue(EScenoEntityKind Kind, FName Field, double Value)
	{
		if (Kind == EScenoEntityKind::Fixture
			&& (Field == TEXT("pos_x") || Field == TEXT("pos_y") || Field == TEXT("pos_z")))
		{
			return ScenoUnits::FromUe(Value);
		}
		return Value;
	}
}

bool ScenoChangeApplier::Apply(FScenoDatabase& Database, const FScenoChangeSet& ChangeSet, bool bUseOldValues, FString& OutError)
{
	if (ChangeSet.Kind == EScenoEntityKind::GroupMember)
	{
		return ApplyMembership(Database, ChangeSet, bUseOldValues, OutError);
	}

	if (ChangeSet.Kind == EScenoEntityKind::FixtureAccessory)
	{
		return ApplyFixtureAccessory(Database, ChangeSet, bUseOldValues, OutError);
	}

	FTableInfo Table;
	if (!GetTableInfo(ChangeSet.Kind, Table))
	{
		OutError = FString::Printf(TEXT("type d'entite non gerable : %d"), static_cast<int32>(ChangeSet.Kind));
		return false;
	}

	if (ChangeSet.Entities.Num() == 0)
	{
		OutError = TEXT("change set sans entite");
		return false;
	}

	FScenoTransaction Transaction(Database);
	if (!Transaction.IsActive())
	{
		OutError = Transaction.GetError();
		return false;
	}

	for (const FScenoEntityEdit& Edit : ChangeSet.Entities)
	{
		// Les creations et suppressions s'inversent en annulant : c'est ce qui rend un import
		// ou une suppression de calque annulable. Sans cette inversion, un Ctrl+Z sur une
		// creation reinsererait la ligne au lieu de la retirer.
		const bool bDelete = bUseOldValues
			? Edit.Operation == EScenoEditOperation::Create
			: Edit.Operation == EScenoEditOperation::Delete;
		const bool bCreate = bUseOldValues
			? Edit.Operation == EScenoEditOperation::Delete
			: Edit.Operation == EScenoEditOperation::Create;

		if (bDelete || bCreate)
		{
			if (bDelete)
			{
				FSQLitePreparedStatement Delete = Database.GetHandle().PrepareStatement(
					*FString::Printf(TEXT("DELETE FROM %s WHERE id = :id;"), Table.Table));
				if (!Delete.IsValid())
				{
					OutError = Database.GetLastError();
					Transaction.Rollback();
					return false;
				}
				Delete.SetBindingValueByName(TEXT(":id"), Edit.EntityId);
				if (!Delete.Execute())
				{
					OutError = FString::Printf(TEXT("suppression de %s impossible : %s"),
						*Edit.EntityId, *Database.GetLastError());
					Transaction.Rollback();
					return false;
				}
				continue;
			}

			if (Edit.CreatedValues.Num() == 0)
			{
				OutError = FString::Printf(TEXT("creation de %s sans valeurs de ligne"), *Edit.EntityId);
				Transaction.Rollback();
				return false;
			}

			TArray<FString> Columns;
			TArray<FString> Binds;
			TArray<FString> Values;
			TArray<bool> Numeric;
			Columns.Add(TEXT("id"));
			Binds.Add(TEXT(":id"));
			Values.Add(Edit.EntityId);
			Numeric.Add(false);

			for (const TPair<FName, FString>& Pair : Edit.CreatedValues)
			{
				if (Pair.Key == TEXT("id"))
				{
					continue;
				}
				const TCHAR* Column = nullptr;
				bool bNumeric = false;
				if (!GetColumnInfo(ChangeSet.Kind, Pair.Key, Column, bNumeric))
				{
					OutError = FString::Printf(TEXT("champ de creation inconnu : %s"), *Pair.Key.ToString());
					Transaction.Rollback();
					return false;
				}
				Columns.Add(Column);
				Binds.Add(FString::Printf(TEXT(":v%d"), Values.Num()));
				Values.Add(Pair.Value);
				Numeric.Add(bNumeric);
			}

			FString ColumnList;
			FString BindList;
			for (int32 Index = 0; Index < Columns.Num(); ++Index)
			{
				ColumnList += (Index > 0 ? TEXT(", ") : TEXT("")) + Columns[Index];
				BindList += (Index > 0 ? TEXT(", ") : TEXT("")) + Binds[Index];
			}

			FSQLitePreparedStatement Insert = Database.GetHandle().PrepareStatement(
				*FString::Printf(TEXT("INSERT INTO %s (%s) VALUES (%s);"),
					Table.Table, *ColumnList, *BindList));
			if (!Insert.IsValid())
			{
				OutError = Database.GetLastError();
				Transaction.Rollback();
				return false;
			}
			for (int32 Index = 0; Index < Values.Num(); ++Index)
			{
				if (Numeric[Index])
				{
					// Le nom de colonne est le nom de champ : la conversion peut decider.
					Insert.SetBindingValueByName(*Binds[Index],
						ToDatabaseValue(ChangeSet.Kind, FName(Columns[Index]), FCString::Atof(*Values[Index])));
				}
				else
				{
					Insert.SetBindingValueByName(*Binds[Index], Values[Index]);
				}
			}
			if (!Insert.Execute())
			{
				OutError = FString::Printf(TEXT("reinsertion de %s impossible : %s"),
					*Edit.EntityId, *Database.GetLastError());
				Transaction.Rollback();
				return false;
			}
			continue;
		}

		for (const FScenoFieldChange& Change : Edit.Changes)
		{
			// La revision est geree par la requete elle-meme : rejouer une valeur figee la ferait reculer.
			if (Change.Field == TEXT("revision"))
			{
				continue;
			}

			const TCHAR* Column = nullptr;
			bool bNumeric = false;
			if (!GetColumnInfo(ChangeSet.Kind, Change.Field, Column, bNumeric))
			{
				OutError = FString::Printf(TEXT("champ inconnu pour l'application : %s"), *Change.Field.ToString());
				Transaction.Rollback();
				return false;
			}

			const FString Value = bUseOldValues ? Change.OldValue : Change.NewValue;
			const FString Sql = FString::Printf(
				TEXT("UPDATE %s SET %s = :value%s WHERE id = :id;"),
				Table.Table, Column, Table.bHasRevision ? TEXT(", revision = revision + 1") : TEXT(""));

			FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
			if (!Statement.IsValid())
			{
				OutError = Database.GetLastError();
				Transaction.Rollback();
				return false;
			}

			if (bNumeric)
			{
				Statement.SetBindingValueByName(TEXT(":value"),
					ToDatabaseValue(ChangeSet.Kind, Change.Field, FCString::Atof(*Value)));
			}
			else
			{
				Statement.SetBindingValueByName(TEXT(":value"), Value);
			}
			Statement.SetBindingValueByName(TEXT(":id"), Edit.EntityId);

			if (!Statement.Execute())
			{
				OutError = FString::Printf(TEXT("application de %s impossible : %s"),
					*Change.Field.ToString(), *Database.GetLastError());
				Transaction.Rollback();
				return false;
			}
		}
	}

	if (!Transaction.Commit())
	{
		OutError = Transaction.GetError();
		return false;
	}
	return true;
}
