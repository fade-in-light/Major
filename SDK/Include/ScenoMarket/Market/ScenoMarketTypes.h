// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoMarketTypes.generated.h"

/** Version semantique MAJOR.MINOR.PATCH. */
struct SCENOMARKET_API FScenoSemanticVersion
{
	int32 Major = 0;
	int32 Minor = 0;
	int32 Patch = 0;

	FScenoSemanticVersion() = default;
	FScenoSemanticVersion(int32 InMajor, int32 InMinor, int32 InPatch)
		: Major(InMajor), Minor(InMinor), Patch(InPatch)
	{
	}

	/** Parse strict : trois entiers separes par des points, sans suffixe. */
	static bool Parse(const FString& Text, FScenoSemanticVersion& OutVersion);

	FString ToString() const;

	/** Comparaison lexicographique : <0 si This < Other, 0 si egal, >0 sinon. */
	int32 Compare(const FScenoSemanticVersion& Other) const;

	bool operator<(const FScenoSemanticVersion& Other) const { return Compare(Other) < 0; }
	bool operator<=(const FScenoSemanticVersion& Other) const { return Compare(Other) <= 0; }
	bool operator==(const FScenoSemanticVersion& Other) const { return Compare(Other) == 0; }
	bool operator!=(const FScenoSemanticVersion& Other) const { return Compare(Other) != 0; }

	/**
	 * Compatibilite SDK : meme version majeure et version courante >= minimum.
	 * Une mineure superieure du SDK reste compatible avec un plugin qui exige une mineure
	 * inferieure ; une majeure differente est refusee.
	 */
	bool IsCompatibleWith(const FScenoSemanticVersion& Minimum) const;
};

/** Version du SDK Sceno livree avec ce plugin. */
namespace ScenoMarket
{
	SCENOMARKET_API FString GetSdkVersionString();
	SCENOMARKET_API FScenoSemanticVersion GetSdkVersion();
}

/** Permissions declaratives connues du SDK. Toute autre permission est refusee. */
namespace ScenoMarketPermissions
{
	SCENOMARKET_API const TArray<FString>& KnownPermissions();
	SCENOMARKET_API bool IsKnown(const FString& Permission);

	static const TCHAR* NetworkUdp = TEXT("network.udp");
	static const TCHAR* NetworkTcp = TEXT("network.tcp");
	static const TCHAR* FilesystemProject = TEXT("filesystem.project");
	static const TCHAR* FilesystemUser = TEXT("filesystem.user");
	static const TCHAR* ProcessSpawn = TEXT("process.spawn");
	static const TCHAR* UiPanel = TEXT("ui.panel");
	static const TCHAR* RenderShader = TEXT("render.shader");
	static const TCHAR* ProtocolRaw = TEXT("protocol.raw");
}

/** Manifeste d'un plugin publie sur le Marketplace. */
USTRUCT(BlueprintType)
struct SCENOMARKET_API FScenoPluginManifest
{
	GENERATED_BODY()

	/** Identifiant inverse-DNS, ex. "com.studio.laserpack". */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Name;

	/** Version semantique du plugin. */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Version;

	/** Version minimale du SDK Sceno exigee. */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString MinSdk;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Author;

	/** Chemin du .uplugin dans l'archive, relatif a la racine du plugin. */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Entry;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	TArray<FString> Permissions;

	/** "ed25519:<base64>" : signature du payload de signature v1. */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Signature;

	/** "sha256:<hex minuscule>" de l'archive. */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Hash;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Description;

	/**
	 * Payload signe, version 1, UTF-8, sans newline final :
	 *   ScenoMarketManifest/1
	 *   id=...
	 *   name=...
	 *   version=...
	 *   minSdk=...
	 *   author=...
	 *   entry=...
	 *   permissions=p1,p2
	 *   hash=sha256:...
	 */
	FString BuildSigningPayload() const;

	/** Verifie les champs, le format d'id/version et les permissions connues. */
	bool Validate(FString& OutError) const;

	/** Parse un objet JSON de manifeste. */
	static bool FromJson(const FString& Json, FScenoPluginManifest& OutManifest, FString& OutError);

	/** Serialise en JSON lisible (sans recalculer hash ni signature). */
	FString ToJson() const;

	FScenoSemanticVersion GetSemanticVersion() const;
	FScenoSemanticVersion GetMinimumSdk() const;

	/** Vrai si l'identifiant respecte la forme inverse-DNS. */
	static bool IsValidId(const FString& InId);
};

/** Entree de catalogue renvoyee par le portail. */
USTRUCT(BlueprintType)
struct SCENOMARKET_API FScenoMarketplaceEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Version;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Author;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Description;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString MinSdk;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString Hash;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Market")
	FString DownloadUrl;

	FScenoSemanticVersion GetSemanticVersion() const;
};

/** Catalogue publie par le portail. */
struct SCENOMARKET_API FScenoMarketplaceCatalog
{
	TArray<FScenoMarketplaceEntry> Entries;

	/** Parse {"sdkVersion":"1.0.0","plugins":[...]}. */
	static bool Parse(const FString& Json, FScenoMarketplaceCatalog& OutCatalog, FString& OutError);

	/** Derniere version compatible avec le SDK courant, ou nullptr. */
	const FScenoMarketplaceEntry* FindLatestCompatible(const FString& PluginId) const;

	/** Toutes les versions d'un plugin, triees de la plus ancienne a la plus recente. */
	TArray<const FScenoMarketplaceEntry*> FindAll(const FString& PluginId) const;
};
