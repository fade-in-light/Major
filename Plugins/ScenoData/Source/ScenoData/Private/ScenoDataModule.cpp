// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "ScenoDataLog.h"

DEFINE_LOG_CATEGORY(LogScenoData);

/**
 * Module de donnees de ScenoSuite.
 *
 * Il n'ouvre aucune base au demarrage : la connexion est ouverte par l'appelant (sous-systeme,
 * banc de mesure, outil) pour que plusieurs projets puissent coexister dans un meme processus.
 */
class FScenoDataModule : public IModuleInterface
{
};

IMPLEMENT_MODULE(FScenoDataModule, ScenoData)
