// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"
#include "Binding/ScenoCommand.h"
#include "Repo/ScenoDataTypes.h"

class FScenoChangeBus;
class FScenoDatabase;
class FScenoUndoStack;

/**
 * Commandes de l'organisation de scene (E12 suite) : calques, rangement des fixtures, groupes.
 *
 * Meme contrat que `FScenoFixtureCommands` : validation, ecriture, **un** change set par action,
 * empilement undo, publication sur le bus. Aucune vue n'ecrit de calque directement.
 *
 * Decisions portees ici :
 *  - une couleur invalide est refusee (jamais remplacee en silence) ;
 *  - un calque verrouille refuse renommage, couleur, rangement et suppression ;
 *  - supprimer un calque non vide est refuse : le change set de suppression ne pourrait pas
 *    restaurer les fixtures qui s'y trouvaient ;
 *  - supprimer un groupe non vide est refuse pour la meme raison ;
 *  - l'appartenance a un groupe s'annule par une transaction a part (`GroupMember`).
 */
class SCENODATA_API FScenoSceneCommands
{
public:
	FScenoSceneCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	/** Optionnel : les actions deviennent annulables. */
	void SetUndoStack(FScenoUndoStack* InUndoStack) { UndoStack = InUndoStack; }

	EScenoCommandStatus CreateLayer(FScenoLayer& InOutLayer, EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus RenameLayer(const FString& LayerId, const FString& Name,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetLayerVisible(const FString& LayerId, bool bVisible,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetLayerLocked(const FString& LayerId, bool bLocked,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetLayerColor(const FString& LayerId, const FString& Color,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetLayerOrder(const FString& LayerId, int32 SortOrder,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus DeleteLayer(const FString& LayerId, EScenoChangeOrigin Origin, FString& OutError);

	/** Range des fixtures dans un calque : une transaction pour tout le lot. */
	EScenoCommandStatus AssignFixturesToLayer(const TArray<FString>& FixtureIds, const FString& LayerId,
		EScenoChangeOrigin Origin, FString& OutError);

	EScenoCommandStatus CreateGroup(FScenoGroup& InOutGroup, EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus RenameGroup(const FString& GroupId, const FString& Name,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus DeleteGroup(const FString& GroupId, EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus AddGroupMember(const FString& GroupId, const FString& FixtureId,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus RemoveGroupMember(const FString& GroupId, const FString& FixtureId,
		EScenoChangeOrigin Origin, FString& OutError);

private:
	void Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin);

	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	FScenoUndoStack* UndoStack = nullptr;
};
