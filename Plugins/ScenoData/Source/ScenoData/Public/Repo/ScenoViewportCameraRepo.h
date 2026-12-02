// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/**
 * Camera du viewport, une par projet (migration 010).
 *
 * La camera n'est pas une entite de scene : elle ne passe ni par un change set ni par l'undo.
 * La deplacer n'est pas une edition du projet, et annuler un deplacement de camera serait une
 * surprise, pas un service.
 */
class SCENODATA_API FScenoViewportCameraRepo
{
public:
	explicit FScenoViewportCameraRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	/** Insere ou remplace la camera du projet (revision incrementee a chaque ecriture). */
	bool Save(const FString& ProjectId, const FScenoViewportCamera& Camera);

	/** false si le projet n'a jamais enregistre de camera. */
	bool Load(const FString& ProjectId, FScenoViewportCamera& OutCamera);

	/** Charge la camera du projet, ou la camera par defaut s'il n'en a pas. */
	FScenoViewportCamera LoadOrDefault(const FString& ProjectId);

private:
	FScenoDatabase& Database;
};
