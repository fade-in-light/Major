// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"

/**
 * Categories de logs par sous-système (etape E03).
 *
 * Regle : un fichier journalise dans **une seule** catégorie, celle de son
 * sous-système. Cela permet de filtrer un journal par sous-système sans connaître
 * l'arborescence du code :
 *
 *   log LogScenoScene  Verbose
 *   log LogScenoPatch  Verbose
 *
 * Elles sont declarees ici et definies une seule fois (ScenoCoreModule.cpp), donc
 * utilisables par tous les modules qui dependent de ScenoCore. Les catégories plus
 * fines qui existaient deja (Donnees, Tracking, Video, noyau) restent en place :
 * voir Docs/Logs.md pour la table complète.
 */

/** Scene : entites, attachements, requetes spatiales. */
SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoScene, Log, All);

/** Patch : DMX, sACN, Art-Net, CITP, OSC, sondes reseau. */
SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoPatch, Log, All);

/** Rendu : laser, pyro, haze, volumetrie, materiaux de rendu. */
SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoRender, Log, All);

/** Import : MVR, GDTF, IES, LDT et leurs rapports. */
SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoImport, Log, All);

/** Application : fenetre, onglets, depot de fixtures, statut. */
SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoApp, Log, All);
