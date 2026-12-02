// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Primitives cryptographiques du Marketplace, adossees a OpenSSL (EVP).
 *
 * - SHA-256 pour l'empreinte d'archive ;
 * - Ed25519 (RFC 8032) pour les manifestes, en mode one-shot : le message complet est
 *   signe/verifie en un appel, conformement a la definition d'Ed25519 (pas de pre-hash).
 */
namespace ScenoMarketCrypto
{
	/** Empreinte SHA-256 en hexadecimal minuscule (64 caracteres). */
	SCENOMARKET_API FString Sha256Hex(const TArray<uint8>& Data);

	/** Empreinte SHA-256 d'un fichier ; false si le fichier est illisible. */
	SCENOMARKET_API bool Sha256File(const FString& FilePath, FString& OutHex, FString& OutError);

	/** Signe un message avec une graine privee Ed25519 de 32 octets. */
	SCENOMARKET_API bool Ed25519Sign(const TArray<uint8>& PrivateKeySeed, const TArray<uint8>& Message,
		TArray<uint8>& OutSignature, FString& OutError);

	/** Verifie une signature Ed25519 de 64 octets avec une cle publique de 32 octets. */
	SCENOMARKET_API bool Ed25519Verify(const TArray<uint8>& PublicKey, const TArray<uint8>& Message,
		const TArray<uint8>& Signature);

	/** Derive la cle publique (32 octets) d'une graine privee (32 octets). */
	SCENOMARKET_API bool Ed25519PublicFromPrivate(const TArray<uint8>& PrivateKeySeed,
		TArray<uint8>& OutPublicKey, FString& OutError);

	/** "ed25519:<base64>" -> octets ; verifie le prefixe et la longueur. */
	SCENOMARKET_API bool ParseSignature(const FString& Text, TArray<uint8>& OutSignature, FString& OutError);

	/** Octets -> "ed25519:<base64>". */
	SCENOMARKET_API FString FormatSignature(const TArray<uint8>& Signature);

	/** "sha256:<hex>" -> hex minuscule ; verifie le prefixe et la longueur. */
	SCENOMARKET_API bool ParseHash(const FString& Text, FString& OutHex, FString& OutError);

	/** Hex minuscule -> "sha256:<hex>". */
	SCENOMARKET_API FString FormatHash(const FString& Hex);
}
