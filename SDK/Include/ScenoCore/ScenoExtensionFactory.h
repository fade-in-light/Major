// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Templates/SharedPointer.h"

class IScenoExtension;

/** Fabrique d'extension : cree une instance neuve (une par chargement). */
using FScenoExtensionFactory = TFunction<TSharedRef<IScenoExtension>()>;

/**
 * Table des fabriques d'extensions.
 *
 * Chaque plugin Sceno enregistre sa fabrique dans StartupModule() et la retire dans
 * ShutdownModule(). Les fonctions etant implementees dans ScenoCore, l'etat est unique
 * et partage par toutes les DLL : un plugin decharge ne laisse pas de pointeur mort.
 */
class SCENOCORE_API FScenoExtensionFactories
{
public:
	/** Enregistre (ou remplace, en journalisant) la fabrique de ExtensionId. */
	static void RegisterFactory(FName ExtensionId, FScenoExtensionFactory Factory);

	/** Retire la fabrique ; a appeler avant tout dechargement de code. */
	static void UnregisterFactory(FName ExtensionId);

	/** Instancie l'extension ; nullptr si aucune fabrique n'est enregistree. */
	static TSharedPtr<IScenoExtension> Create(FName ExtensionId);

	static bool HasFactory(FName ExtensionId);

	static TArray<FName> GetRegisteredIds();

	static void Reset();
};
