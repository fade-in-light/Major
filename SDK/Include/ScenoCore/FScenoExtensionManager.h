// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "FScenoServiceRegistry.h"
#include "Templates/SharedPointer.h"

class IScenoExtension;

/** Etat d'une extension connue du noyau. */
struct SCENOCORE_API FScenoExtensionRecord
{
	/** Identifiant declare par l'extension (convention : nom du plugin). */
	FName ExtensionId;

	/** Nom du plugin hebergeur. */
	FString PluginName;

	/** Version semantique declaree par l'extension. */
	FString SemanticVersion;

	/** Dependances declarees par l'extension. */
	TArray<FName> Dependencies;

	/** Instance courante ; nulle quand le code de l'extension est decharge. */
	TSharedPtr<IScenoExtension> Instance;

	/** Vrai si l'extension est active (OnActivate appele, services en place). */
	bool bActive = false;

	/** Vrai si c'est le noyau qui a charge le module (donc qu'il peut le decharger). */
	bool bModuleLoadedByManager = false;
};

/**
 * Noyau d'extensibilite de ScenoSuite.
 *
 * Responsabilites :
 * - decouverte des plugins Sceno* via IPluginManager et chargement de leurs modules ;
 * - construction du graphe de dependances declare par les extensions ;
 * - tri topologique (Kahn) et rejet explicite des cycles / dependances manquantes ;
 * - cycle de vie : activation, desactivation, dechargement et rechargement a chaud.
 *
 * Le manager vit au niveau du module (pas d'un monde) : il est disponible dans l'editeur
 * comme en jeu. Il doit etre sollicite depuis le thread principal.
 */
class SCENOCORE_API FScenoExtensionManager
{
public:
	static FScenoExtensionManager& Get();

	/** Decouvre les extensions et construit le graphe. Idempotent. */
	bool Initialize(FString* OutError = nullptr);

	/** Desactive tout, vide le registre et oublie les extensions. */
	void Shutdown();

	/** Rescanne les plugins Sceno* (chargement a chaud des modules si necessaire). */
	bool RefreshDiscoveredExtensions(FString* OutError = nullptr);

	/** Active toutes les extensions decouvertes dans l'ordre topologique. */
	int32 ActivateAll();

	/** Desactive toutes les extensions actives (ordre inverse de l'activation). */
	void DeactivateAll();

	/** Charge le module si besoin, active les dependances puis l'extension. */
	bool LoadExtension(FName ExtensionId, FString* OutError = nullptr);

	/** Desactive l'extension, retire ses services et decharge son module si possible. */
	bool UnloadExtension(FName ExtensionId, FString* OutError = nullptr);

	bool IsExtensionActive(FName ExtensionId) const;

	/** Identifiants des extensions actives, tries. */
	TArray<FName> GetLoadedExtensions() const;

	/** Identifiants de toutes les extensions decouvertes, tries. */
	TArray<FName> GetDiscoveredExtensions() const;

	/** Dernier ordre d'activation calcule (vide si le graphe est invalide). */
	TArray<FName> GetActivationOrder() const { return LastActivationOrder; }

	/** Version semantique declaree par une extension. */
	bool GetExtensionVersion(FName ExtensionId, FString& OutVersion) const;

	/** Derniere erreur de graphe (cycle, dependance manquante), vide si le graphe est sain. */
	const FString& GetLastGraphError() const { return LastGraphError; }

	/** Registre de services partage. */
	FScenoServiceRegistry& GetServiceRegistry() { return ServiceRegistry; }
	const FScenoServiceRegistry& GetServiceRegistry() const { return ServiceRegistry; }

private:
	/** Graphe id -> dependances, construit depuis les enregistrements. */
	TMap<FName, TArray<FName>> BuildDependencyMap() const;

	/** Charge le module et instancie l'extension si necessaire. */
	bool EnsureExtensionInstance(FScenoExtensionRecord& Record, FString& OutError);

	/** Active une extension dont les dependances sont deja actives. */
	bool ActivateExtension(FName ExtensionId, FString& OutError);

	/** Desactive une extension et retire ses services. */
	bool DeactivateExtension(FName ExtensionId);

	/** Ensemble {identifiant} + fermeture transitive des dependances. */
	bool CollectDependencyClosure(FName ExtensionId, TSet<FName>& OutClosure, FString& OutError) const;

	TMap<FName, FScenoExtensionRecord> Records;
	TArray<FName> LastActivationOrder;
	FScenoServiceRegistry ServiceRegistry;
	FString LastGraphError;
	bool bInitialized = false;
};
