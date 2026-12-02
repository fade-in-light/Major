// Copyright Epic Games, Inc. All Rights Reserved.

#include "Market/ScenoCrypto.h"

#include "Misc/Base64.h"
#include "Misc/FileHelper.h"

// OpenSSL declare un typedef global `UI`, en collision avec le namespace `UI` des
// macros UINTERFACE d'Unreal. On le renomme le temps de l'inclusion.
#pragma push_macro("UI")
#undef UI
#define UI OSSL_UI
#include <openssl/evp.h>
#pragma pop_macro("UI")

namespace ScenoMarketCryptoPrivate
{
	FString ToHex(const uint8* Data, int32 Num)
	{
		static const TCHAR* Digits = TEXT("0123456789abcdef");
		FString Out;
		Out.Reserve(Num * 2);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Out.AppendChar(Digits[Data[Index] >> 4]);
			Out.AppendChar(Digits[Data[Index] & 0x0f]);
		}
		return Out;
	}

	bool IsLowerHex(const FString& Text, int32 ExpectedLength)
	{
		if (Text.Len() != ExpectedLength)
		{
			return false;
		}
		for (const TCHAR Character : Text)
		{
			const bool bDigit = Character >= TEXT('0') && Character <= TEXT('9');
			const bool bLower = Character >= TEXT('a') && Character <= TEXT('f');
			if (!bDigit && !bLower)
			{
				return false;
			}
		}
		return true;
	}

	EVP_PKEY* MakeRawKey(bool bPrivate, const TArray<uint8>& Key)
	{
		if (Key.Num() != 32)
		{
			return nullptr;
		}
		return bPrivate
			? EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, Key.GetData(), Key.Num())
			: EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, Key.GetData(), Key.Num());
	}
}

FString ScenoMarketCrypto::Sha256Hex(const TArray<uint8>& Data)
{
	uint8 Digest[EVP_MAX_MD_SIZE];
	unsigned int DigestLength = 0;
	if (EVP_Digest(Data.GetData(), static_cast<size_t>(Data.Num()), Digest, &DigestLength,
		EVP_sha256(), nullptr) != 1 || DigestLength != 32)
	{
		return FString();
	}
	return ScenoMarketCryptoPrivate::ToHex(Digest, static_cast<int32>(DigestLength));
}

bool ScenoMarketCrypto::Sha256File(const FString& FilePath, FString& OutHex, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *FilePath))
	{
		OutError = FString::Printf(TEXT("lecture impossible : %s"), *FilePath);
		return false;
	}
	OutHex = Sha256Hex(Bytes);
	if (OutHex.IsEmpty())
	{
		OutError = TEXT("SHA-256 indisponible (OpenSSL)");
		return false;
	}
	return true;
}

bool ScenoMarketCrypto::Ed25519Sign(const TArray<uint8>& PrivateKeySeed, const TArray<uint8>& Message,
	TArray<uint8>& OutSignature, FString& OutError)
{
	EVP_PKEY* Key = ScenoMarketCryptoPrivate::MakeRawKey(true, PrivateKeySeed);
	if (Key == nullptr)
	{
		OutError = TEXT("cle privee Ed25519 invalide (32 octets attendus)");
		return false;
	}

	EVP_MD_CTX* Context = EVP_MD_CTX_new();
	bool bOk = false;
	if (Context != nullptr && EVP_DigestSignInit(Context, nullptr, nullptr, nullptr, Key) == 1)
	{
		size_t SignatureLength = 64;
		OutSignature.SetNumZeroed(64);
		if (EVP_DigestSign(Context, OutSignature.GetData(), &SignatureLength,
			Message.GetData(), static_cast<size_t>(Message.Num())) == 1 && SignatureLength == 64)
		{
			bOk = true;
		}
	}

	if (Context != nullptr)
	{
		EVP_MD_CTX_free(Context);
	}
	EVP_PKEY_free(Key);

	if (!bOk)
	{
		OutError = TEXT("signature Ed25519 impossible");
	}
	return bOk;
}

bool ScenoMarketCrypto::Ed25519Verify(const TArray<uint8>& PublicKey, const TArray<uint8>& Message,
	const TArray<uint8>& Signature)
{
	if (Signature.Num() != 64)
	{
		return false;
	}

	EVP_PKEY* Key = ScenoMarketCryptoPrivate::MakeRawKey(false, PublicKey);
	if (Key == nullptr)
	{
		return false;
	}

	EVP_MD_CTX* Context = EVP_MD_CTX_new();
	bool bValid = false;
	if (Context != nullptr && EVP_DigestVerifyInit(Context, nullptr, nullptr, nullptr, Key) == 1)
	{
		bValid = EVP_DigestVerify(Context, Signature.GetData(), static_cast<size_t>(Signature.Num()),
			Message.GetData(), static_cast<size_t>(Message.Num())) == 1;
	}

	if (Context != nullptr)
	{
		EVP_MD_CTX_free(Context);
	}
	EVP_PKEY_free(Key);
	return bValid;
}

bool ScenoMarketCrypto::Ed25519PublicFromPrivate(const TArray<uint8>& PrivateKeySeed,
	TArray<uint8>& OutPublicKey, FString& OutError)
{
	EVP_PKEY* Key = ScenoMarketCryptoPrivate::MakeRawKey(true, PrivateKeySeed);
	if (Key == nullptr)
	{
		OutError = TEXT("cle privee Ed25519 invalide (32 octets attendus)");
		return false;
	}

	size_t PublicLength = 32;
	OutPublicKey.SetNumZeroed(32);
	const bool bOk = EVP_PKEY_get_raw_public_key(Key, OutPublicKey.GetData(), &PublicLength) == 1
		&& PublicLength == 32;
	EVP_PKEY_free(Key);

	if (!bOk)
	{
		OutError = TEXT("derivation de la cle publique Ed25519 impossible");
	}
	return bOk;
}

bool ScenoMarketCrypto::ParseSignature(const FString& Text, TArray<uint8>& OutSignature, FString& OutError)
{
	const FString Prefix(TEXT("ed25519:"));
	if (!Text.StartsWith(Prefix, ESearchCase::CaseSensitive))
	{
		OutError = TEXT("signature : prefixe 'ed25519:' attendu");
		return false;
	}

	const FString Payload = Text.Mid(Prefix.Len());
	if (!FBase64::Decode(Payload, OutSignature) || OutSignature.Num() != 64)
	{
		OutError = TEXT("signature : base64 invalide ou longueur differente de 64 octets");
		return false;
	}
	return true;
}

FString ScenoMarketCrypto::FormatSignature(const TArray<uint8>& Signature)
{
	return FString::Printf(TEXT("ed25519:%s"), *FBase64::Encode(Signature));
}

bool ScenoMarketCrypto::ParseHash(const FString& Text, FString& OutHex, FString& OutError)
{
	const FString Prefix(TEXT("sha256:"));
	if (!Text.StartsWith(Prefix, ESearchCase::CaseSensitive))
	{
		OutError = TEXT("hash : prefixe 'sha256:' attendu");
		return false;
	}

	const FString Hex = Text.Mid(Prefix.Len());
	if (!ScenoMarketCryptoPrivate::IsLowerHex(Hex, 64))
	{
		OutError = TEXT("hash : 64 caracteres hexadecimaux minuscules attendus");
		return false;
	}
	OutHex = Hex;
	return true;
}

FString ScenoMarketCrypto::FormatHash(const FString& Hex)
{
	return FString::Printf(TEXT("sha256:%s"), *Hex);
}
