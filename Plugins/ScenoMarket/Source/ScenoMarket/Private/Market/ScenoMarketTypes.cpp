// Copyright Epic Games, Inc. All Rights Reserved.

#include "Market/ScenoMarketTypes.h"

#include "Dom/JsonObject.h"
#include "Market/ScenoCrypto.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace ScenoMarketPrivate
{
	const TCHAR* SdkVersion = TEXT("1.0.0");

	bool IsDigits(const FString& Text)
	{
		if (Text.IsEmpty())
		{
			return false;
		}
		for (const TCHAR Character : Text)
		{
			if (Character < TEXT('0') || Character > TEXT('9'))
			{
				return false;
			}
		}
		return true;
	}

	bool IsSafeRelativePath(const FString& Path)
	{
		if (Path.IsEmpty() || Path.StartsWith(TEXT("/")) || Path.Contains(TEXT("\\"))
			|| Path.Contains(TEXT(":")))
		{
			return false;
		}

		TArray<FString> Segments;
		Path.ParseIntoArray(Segments, TEXT("/"), false);
		for (const FString& Segment : Segments)
		{
			if (Segment.IsEmpty() || Segment == TEXT(".") || Segment == TEXT(".."))
			{
				return false;
			}
		}
		return true;
	}

	bool ReadString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FString& OutValue, FString& OutError)
	{
		if (!Object.IsValid() || !Object->TryGetStringField(Field, OutValue))
		{
			OutError = FString::Printf(TEXT("champ '%s' manquant ou non textuel"), Field);
			return false;
		}
		return true;
	}
}

FString ScenoMarket::GetSdkVersionString()
{
	return ScenoMarketPrivate::SdkVersion;
}

FScenoSemanticVersion ScenoMarket::GetSdkVersion()
{
	FScenoSemanticVersion Version;
	FScenoSemanticVersion::Parse(GetSdkVersionString(), Version);
	return Version;
}

bool FScenoSemanticVersion::Parse(const FString& Text, FScenoSemanticVersion& OutVersion)
{
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT("."), false);
	if (Parts.Num() != 3 || !ScenoMarketPrivate::IsDigits(Parts[0])
		|| !ScenoMarketPrivate::IsDigits(Parts[1]) || !ScenoMarketPrivate::IsDigits(Parts[2]))
	{
		return false;
	}

	// Semver strict : pas de zeros de tete ("01").
	for (const FString& Part : Parts)
	{
		if (Part.Len() > 1 && Part[0] == TEXT('0'))
		{
			return false;
		}
	}

	FScenoSemanticVersion Version;
	Version.Major = FCString::Atoi(*Parts[0]);
	Version.Minor = FCString::Atoi(*Parts[1]);
	Version.Patch = FCString::Atoi(*Parts[2]);
	if (Version.Major < 0 || Version.Minor < 0 || Version.Patch < 0)
	{
		return false;
	}
	OutVersion = Version;
	return true;
}

FString FScenoSemanticVersion::ToString() const
{
	return FString::Printf(TEXT("%d.%d.%d"), Major, Minor, Patch);
}

int32 FScenoSemanticVersion::Compare(const FScenoSemanticVersion& Other) const
{
	if (Major != Other.Major)
	{
		return Major < Other.Major ? -1 : 1;
	}
	if (Minor != Other.Minor)
	{
		return Minor < Other.Minor ? -1 : 1;
	}
	if (Patch != Other.Patch)
	{
		return Patch < Other.Patch ? -1 : 1;
	}
	return 0;
}

bool FScenoSemanticVersion::IsCompatibleWith(const FScenoSemanticVersion& Minimum) const
{
	return Major == Minimum.Major && Compare(Minimum) >= 0;
}

const TArray<FString>& ScenoMarketPermissions::KnownPermissions()
{
	static const TArray<FString> Permissions = {
		TEXT("network.udp"),
		TEXT("network.tcp"),
		TEXT("filesystem.project"),
		TEXT("filesystem.user"),
		TEXT("process.spawn"),
		TEXT("ui.panel"),
		TEXT("render.shader"),
		TEXT("protocol.raw")
	};
	return Permissions;
}

bool ScenoMarketPermissions::IsKnown(const FString& Permission)
{
	return KnownPermissions().Contains(Permission);
}

bool FScenoPluginManifest::IsValidId(const FString& InId)
{
	if (InId.IsEmpty() || InId.Len() > 128 || !InId.Contains(TEXT("."))
		|| InId.StartsWith(TEXT(".")) || InId.EndsWith(TEXT(".")) || InId.Contains(TEXT("..")))
	{
		return false;
	}

	for (const TCHAR Character : InId)
	{
		const bool bAllowed = (Character >= TEXT('a') && Character <= TEXT('z'))
			|| (Character >= TEXT('0') && Character <= TEXT('9'))
			|| Character == TEXT('.') || Character == TEXT('_') || Character == TEXT('-');
		if (!bAllowed)
		{
			return false;
		}
	}

	TArray<FString> Segments;
	InId.ParseIntoArray(Segments, TEXT("."), false);
	for (const FString& Segment : Segments)
	{
		if (Segment.IsEmpty())
		{
			return false;
		}
	}
	return true;
}

FString FScenoPluginManifest::BuildSigningPayload() const
{
	TArray<FString> Lines;
	Lines.Add(TEXT("ScenoMarketManifest/1"));
	Lines.Add(FString::Printf(TEXT("id=%s"), *Id));
	Lines.Add(FString::Printf(TEXT("name=%s"), *Name));
	Lines.Add(FString::Printf(TEXT("version=%s"), *Version));
	Lines.Add(FString::Printf(TEXT("minSdk=%s"), *MinSdk));
	Lines.Add(FString::Printf(TEXT("author=%s"), *Author));
	Lines.Add(FString::Printf(TEXT("entry=%s"), *Entry));
	Lines.Add(FString::Printf(TEXT("permissions=%s"), *FString::Join(Permissions, TEXT(","))));
	Lines.Add(FString::Printf(TEXT("hash=%s"), *Hash));
	return FString::Join(Lines, TEXT("\n"));
}

bool FScenoPluginManifest::Validate(FString& OutError) const
{
	if (!IsValidId(Id))
	{
		OutError = FString::Printf(TEXT("identifiant invalide '%s' (forme inverse-DNS minuscule attendue)"), *Id);
		return false;
	}
	if (Name.TrimStartAndEnd().IsEmpty() || Name.Len() > 120)
	{
		OutError = TEXT("nom du plugin manquant ou trop long (120 caracteres max)");
		return false;
	}
	if (Author.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("auteur manquant");
		return false;
	}

	FScenoSemanticVersion PluginVersion;
	if (!FScenoSemanticVersion::Parse(Version, PluginVersion))
	{
		OutError = FString::Printf(TEXT("version semantique invalide '%s'"), *Version);
		return false;
	}
	FScenoSemanticVersion RequiredSdk;
	if (!FScenoSemanticVersion::Parse(MinSdk, RequiredSdk))
	{
		OutError = FString::Printf(TEXT("minSdk invalide '%s'"), *MinSdk);
		return false;
	}

	if (!ScenoMarketPrivate::IsSafeRelativePath(Entry) || !Entry.EndsWith(TEXT(".uplugin"), ESearchCase::CaseSensitive))
	{
		OutError = FString::Printf(TEXT("entree invalide '%s' (chemin relatif vers un .uplugin attendu)"), *Entry);
		return false;
	}

	if (Permissions.Num() == 0)
	{
		OutError = TEXT("aucune permission declaree : le manifeste doit lister au moins une permission");
		return false;
	}
	for (const FString& Permission : Permissions)
	{
		if (!ScenoMarketPermissions::IsKnown(Permission))
		{
			OutError = FString::Printf(TEXT("permission inconnue '%s'"), *Permission);
			return false;
		}
	}

	FString Hex;
	if (!ScenoMarketCrypto::ParseHash(Hash, Hex, OutError))
	{
		return false;
	}

	TArray<uint8> SignatureBytes;
	if (!ScenoMarketCrypto::ParseSignature(Signature, SignatureBytes, OutError))
	{
		return false;
	}

	return true;
}

bool FScenoPluginManifest::FromJson(const FString& Json, FScenoPluginManifest& OutManifest, FString& OutError)
{
	TSharedPtr<FJsonObject> Object;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
	{
		OutError = TEXT("manifeste : JSON invalide");
		return false;
	}

	FScenoPluginManifest Manifest;
	if (!ScenoMarketPrivate::ReadString(Object, TEXT("id"), Manifest.Id, OutError)
		|| !ScenoMarketPrivate::ReadString(Object, TEXT("name"), Manifest.Name, OutError)
		|| !ScenoMarketPrivate::ReadString(Object, TEXT("version"), Manifest.Version, OutError)
		|| !ScenoMarketPrivate::ReadString(Object, TEXT("minSdk"), Manifest.MinSdk, OutError)
		|| !ScenoMarketPrivate::ReadString(Object, TEXT("author"), Manifest.Author, OutError)
		|| !ScenoMarketPrivate::ReadString(Object, TEXT("entry"), Manifest.Entry, OutError)
		|| !ScenoMarketPrivate::ReadString(Object, TEXT("signature"), Manifest.Signature, OutError)
		|| !ScenoMarketPrivate::ReadString(Object, TEXT("hash"), Manifest.Hash, OutError))
	{
		return false;
	}

	Object->TryGetStringField(TEXT("description"), Manifest.Description);

	const TArray<TSharedPtr<FJsonValue>>* PermissionValues = nullptr;
	if (!Object->TryGetArrayField(TEXT("permissions"), PermissionValues) || PermissionValues == nullptr)
	{
		OutError = TEXT("champ 'permissions' manquant ou non tableau");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *PermissionValues)
	{
		FString Permission;
		if (!Value.IsValid() || !Value->TryGetString(Permission))
		{
			OutError = TEXT("permissions : chaines attendues");
			return false;
		}
		Manifest.Permissions.Add(Permission);
	}

	OutManifest = Manifest;
	return true;
}

FString FScenoPluginManifest::ToJson() const
{
	const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	Object->SetStringField(TEXT("id"), Id);
	Object->SetStringField(TEXT("name"), Name);
	Object->SetStringField(TEXT("version"), Version);
	Object->SetStringField(TEXT("minSdk"), MinSdk);
	Object->SetStringField(TEXT("author"), Author);
	Object->SetStringField(TEXT("entry"), Entry);
	Object->SetStringField(TEXT("signature"), Signature);
	Object->SetStringField(TEXT("hash"), Hash);
	if (!Description.IsEmpty())
	{
		Object->SetStringField(TEXT("description"), Description);
	}

	TArray<TSharedPtr<FJsonValue>> PermissionValues;
	for (const FString& Permission : Permissions)
	{
		PermissionValues.Add(MakeShared<FJsonValueString>(Permission));
	}
	Object->SetArrayField(TEXT("permissions"), PermissionValues);

	FString Output;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Output);
	FJsonSerializer::Serialize(Object, Writer);
	return Output;
}

FScenoSemanticVersion FScenoPluginManifest::GetSemanticVersion() const
{
	FScenoSemanticVersion Result;
	FScenoSemanticVersion::Parse(Version, Result);
	return Result;
}

FScenoSemanticVersion FScenoPluginManifest::GetMinimumSdk() const
{
	FScenoSemanticVersion Result;
	FScenoSemanticVersion::Parse(MinSdk, Result);
	return Result;
}

FScenoSemanticVersion FScenoMarketplaceEntry::GetSemanticVersion() const
{
	FScenoSemanticVersion Result;
	FScenoSemanticVersion::Parse(Version, Result);
	return Result;
}

bool FScenoMarketplaceCatalog::Parse(const FString& Json, FScenoMarketplaceCatalog& OutCatalog, FString& OutError)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("catalogue : JSON invalide");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* PluginValues = nullptr;
	if (!Root->TryGetArrayField(TEXT("plugins"), PluginValues) || PluginValues == nullptr)
	{
		OutError = TEXT("catalogue : champ 'plugins' manquant");
		return false;
	}

	FScenoMarketplaceCatalog Catalog;
	for (const TSharedPtr<FJsonValue>& Value : *PluginValues)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Object) || Object == nullptr)
		{
			OutError = TEXT("catalogue : objet plugin attendu");
			return false;
		}

		FScenoMarketplaceEntry Entry;
		if (!ScenoMarketPrivate::ReadString(*Object, TEXT("id"), Entry.Id, OutError)
			|| !ScenoMarketPrivate::ReadString(*Object, TEXT("name"), Entry.Name, OutError)
			|| !ScenoMarketPrivate::ReadString(*Object, TEXT("version"), Entry.Version, OutError)
			|| !ScenoMarketPrivate::ReadString(*Object, TEXT("author"), Entry.Author, OutError)
			|| !ScenoMarketPrivate::ReadString(*Object, TEXT("minSdk"), Entry.MinSdk, OutError)
			|| !ScenoMarketPrivate::ReadString(*Object, TEXT("hash"), Entry.Hash, OutError)
			|| !ScenoMarketPrivate::ReadString(*Object, TEXT("downloadUrl"), Entry.DownloadUrl, OutError))
		{
			return false;
		}
		(*Object)->TryGetStringField(TEXT("description"), Entry.Description);

		if (!FScenoPluginManifest::IsValidId(Entry.Id))
		{
			OutError = FString::Printf(TEXT("catalogue : identifiant invalide '%s'"), *Entry.Id);
			return false;
		}
		FScenoSemanticVersion VersionValue;
		if (!FScenoSemanticVersion::Parse(Entry.Version, VersionValue))
		{
			OutError = FString::Printf(TEXT("catalogue : version invalide '%s'"), *Entry.Version);
			return false;
		}
		if (!FScenoSemanticVersion::Parse(Entry.MinSdk, VersionValue))
		{
			OutError = FString::Printf(TEXT("catalogue : minSdk invalide '%s'"), *Entry.MinSdk);
			return false;
		}
		if (!Entry.Hash.StartsWith(TEXT("sha256:"), ESearchCase::CaseSensitive))
		{
			OutError = FString::Printf(TEXT("catalogue : hash invalide pour '%s'"), *Entry.Id);
			return false;
		}

		Catalog.Entries.Add(Entry);
	}

	OutCatalog = Catalog;
	return true;
}

TArray<const FScenoMarketplaceEntry*> FScenoMarketplaceCatalog::FindAll(const FString& PluginId) const
{
	TArray<const FScenoMarketplaceEntry*> Matches;
	for (const FScenoMarketplaceEntry& Entry : Entries)
	{
		if (Entry.Id == PluginId)
		{
			Matches.Add(&Entry);
		}
	}
	Matches.Sort([](const FScenoMarketplaceEntry& A, const FScenoMarketplaceEntry& B)
	{
		return A.GetSemanticVersion() < B.GetSemanticVersion();
	});
	return Matches;
}

const FScenoMarketplaceEntry* FScenoMarketplaceCatalog::FindLatestCompatible(const FString& PluginId) const
{
	const TArray<const FScenoMarketplaceEntry*> Matches = FindAll(PluginId);
	const FScenoSemanticVersion Sdk = ScenoMarket::GetSdkVersion();
	for (int32 Index = Matches.Num() - 1; Index >= 0; --Index)
	{
		const FScenoMarketplaceEntry* Entry = Matches[Index];
		FScenoSemanticVersion Minimum;
		if (FScenoSemanticVersion::Parse(Entry->MinSdk, Minimum) && Sdk.IsCompatibleWith(Minimum))
		{
			return Entry;
		}
	}
	return nullptr;
}
