// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Scene/ScenoRoom.h"

class FScenoDatabase;
class FScenoChangeBus;

/**
 * Pont entre le module App (projets) et le module Viewport.
 *
 * Le viewport est ouvert de maniere independante (console ou ligne de commande) ; l'app
 * l'utilise pour pousser le projet courant dans le viewport sans couplage direct des
 * modules. Toute fonction est sans effet si aucune fenetre de viewport n'est ouverte.
 */
namespace ScenoViewportBridge
{
	/** Branche le viewport ouvert sur la base d'un projet. Charge fixtures et cables. */
	SCENOVIEWPORT_API void ConnectToProject(FScenoDatabase& Database, const FString& ProjectId, FScenoChangeBus* Bus);

	/** Deconnecte le viewport de tout projet (retour au mode demo). */
	SCENOVIEWPORT_API void DisconnectFromProject();

	/** Vrai si le viewport est branche sur un projet. */
	SCENOVIEWPORT_API bool IsConnectedToProject();

	/** Pousse la salle active dans le viewport ouvert. Faux si aucune fenetre n'est ouverte. */
	SCENOVIEWPORT_API bool SetRoom(const FScenoRoom& Room);
	/** Retire la salle du viewport ouvert. */
	SCENOVIEWPORT_API void ClearRoom();
	/** Relit types, fixtures, cables et salle apres une restauration de snapshot. */
	SCENOVIEWPORT_API void ReloadScene();
}