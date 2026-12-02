// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Market/ScenoMarketTypes.h"

/** Code d'echec stable, utilisable par le portail et les tests. */
enum class EScenoInstallError : uint8
{
	None = 0,
	InvalidManifest,
	UnsupportedPermission,
	HashMismatch,
	InvalidSignature,
	MissingTrustedKey,
	SdkTooOld,
	Revoked,
	UnsafeArchive,
	MissingEntry,
	IoError,
	AlreadyInstalled,
	NotInstalled,
	Unsupported
};

/** Politique d'installation cote client. */
struct SCENOMARKET_API FScenoInstallOptions
{
	/** Racine des plugins installes ; par defaut <Projet>/Plugins. */
	FString InstallRoot;

	/** Cle publique Ed25519 de confiance, 32 octets bruts. Obligatoire. */
	TArray<uint8> TrustedPublicKey;

	/** Autorise le remplacement d'une version plus ancienne. */
	bool bAllowUpgrade = false;

	/** Empreintes sha256 (avec ou sans prefixe) revoquees par le portail. */
	TArray<FString> RevokedHashes;

	/** Ecrit l'audit dans Saved/ScenoMarket/install.log. */
	bool bWriteAuditLog = true;
};

struct SCENOMARKET_API FScenoInstallResult
{
	bool bSuccess = false;
	EScenoInstallError Error = EScenoInstallError::None;
	FString ErrorMessage;
	FString InstalledPluginName;
	FString InstalledPath;
	FScenoPluginManifest Manifest;
};

/**
 * Garde de permissions declaratives.
 *
 * Un plugin ne peut appeler une capacite que si sa permission figure dans son manifeste
 * installe. C'est une barriere applicative (pas un bac a sable OS) : elle bloque les appels
 * qui passent par cette API, pas un appel direct a une API moteur.
 */
class SCENOMARKET_API FScenoPluginPermissionGuard
{
public:
	static void RegisterPlugin(const FString& PluginId, const TArray<FString>& Permissions);
	static void UnregisterPlugin(const FString& PluginId);
	static bool HasPermission(const FString& PluginId, const FString& Permission);
	static TArray<FString> GetPermissions(const FString& PluginId);
	static void Reset();
};

/**
 * Installation et cycle de vie des plugins du Marketplace.
 *
 * Sequence : validation du manifeste -> SHA-256 -> signature Ed25519 -> compatibilite SDK ->
 * revocation -> lecture ZIP (chemins surs, taille bornee) -> extraction atomique ->
 * audit -> enregistrement des permissions -> activation a chaud si ExplicitlyLoaded.
 *
 * L'extraction ZIP est disponible dans l'editeur uniquement (module FileUtilities).
 */
class SCENOMARKET_API FScenoPluginInstaller
{
public:
	/** Racine par defaut : <Projet>/Plugins. */
	static FString GetDefaultInstallRoot();

	/**
	 * Verifie un couple archive + manifeste sans rien ecrire.
	 * Remplit OutManifest et, en cas d'echec, OutErrorCode/OutError.
	 */
	static bool VerifyPackage(const FString& ArchivePath, const FString& ManifestJson,
		const FScenoInstallOptions& Options, FScenoPluginManifest& OutManifest,
		EScenoInstallError& OutErrorCode, FString& OutError);

	/** Verifie puis installe. */
	static FScenoInstallResult InstallArchive(const FString& ArchivePath, const FString& ManifestJson,
		const FScenoInstallOptions& Options);

	/**
	 * Rescanne les plugins puis monte le plugin installe (sans redemarrage).
	 * Le .uplugin doit declarer ExplicitlyLoaded. Active aussi l'extension Sceno si elle existe.
	 */
	static bool ActivateInstalledPlugin(const FString& PluginName, FString& OutError);

	/** Desactive l'extension puis supprime le repertoire installe. */
	static bool Uninstall(const FString& PluginName, const FString& InstallRoot, FString& OutError);

	/** Noms des plugins installes (presence d'un market.json). */
	static TArray<FString> ListInstalled(const FString& InstallRoot);

	/** Audit lisible d'une installation. */
	static FString GetAuditLogPath();

private:
	static bool ReadArchiveFiles(const FString& ArchivePath, const FString& Entry,
		TArray<TPair<FString, TArray<uint8>>>& OutFiles, FString& OutResolvedEntry, FString& OutError);

	static void AppendAudit(const FString& Line);
};
