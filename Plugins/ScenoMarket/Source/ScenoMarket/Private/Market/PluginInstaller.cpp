// Copyright Epic Games, Inc. All Rights Reserved.

#include "Market/ScenoPluginInstaller.h"

#include "FScenoExtensionManager.h"
#include "HAL/PlatformFileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Market/ScenoCrypto.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "PluginDescriptor.h"

#if WITH_EDITOR
#include "FileUtilities/ZipArchiveReader.h"
#endif

namespace ScenoMarketInstallerPrivate
{
	constexpr int32 MaxArchiveFiles = 512;
	constexpr int64 MaxArchiveBytes = 256ll * 1024ll * 1024ll;
	constexpr int64 MaxSingleFileBytes = 64ll * 1024ll * 1024ll;

	TMap<FString, TArray<FString>> PermissionRegistry;

	FString NormalizeHash(const FString& Text)
	{
		FString Hex = Text;
		if (Hex.StartsWith(TEXT("sha256:"), ESearchCase::CaseSensitive))
		{
			Hex = Hex.Mid(7);
		}
		return Hex.ToLower();
	}

	bool IsSafeEntry(const FString& Entry)
	{
		if (Entry.IsEmpty() || Entry.StartsWith(TEXT("/")) || Entry.Contains(TEXT("\\"))
			|| Entry.Contains(TEXT(":")))
		{
			return false;
		}
		TArray<FString> Segments;
		Entry.ParseIntoArray(Segments, TEXT("/"), false);
		for (const FString& Segment : Segments)
		{
			if (Segment.IsEmpty() || Segment == TEXT(".") || Segment == TEXT(".."))
			{
				return false;
			}
		}
		return true;
	}

	bool IsValidPluginName(const FString& Name)
	{
		if (Name.IsEmpty() || Name.Len() > 64)
		{
			return false;
		}
		for (const TCHAR Character : Name)
		{
			const bool bAllowed = (Character >= TEXT('A') && Character <= TEXT('Z'))
				|| (Character >= TEXT('a') && Character <= TEXT('z'))
				|| (Character >= TEXT('0') && Character <= TEXT('9')) || Character == TEXT('_');
			if (!bAllowed)
			{
				return false;
			}
		}
		return true;
	}

	bool IsUnderRoot(const FString& Root, const FString& Candidate)
	{
		FString RootFull = FPaths::ConvertRelativePathToFull(Root);
		FString CandidateFull = FPaths::ConvertRelativePathToFull(Candidate);
		FPaths::RemoveDuplicateSlashes(RootFull);
		FPaths::RemoveDuplicateSlashes(CandidateFull);
		RootFull.RemoveFromEnd(TEXT("/"));
		CandidateFull.RemoveFromEnd(TEXT("/"));
#if PLATFORM_WINDOWS
		constexpr ESearchCase::Type Comparison = ESearchCase::IgnoreCase;
#else
		constexpr ESearchCase::Type Comparison = ESearchCase::CaseSensitive;
#endif
		return CandidateFull.StartsWith(RootFull + TEXT("/"), Comparison);
	}

	void SetError(EScenoInstallError Code, const FString& Message,
		EScenoInstallError& OutCode, FString& OutError)
	{
		OutCode = Code;
		OutError = Message;
	}
}

void FScenoPluginPermissionGuard::RegisterPlugin(const FString& PluginId, const TArray<FString>& Permissions)
{
	ScenoMarketInstallerPrivate::PermissionRegistry.Add(PluginId, Permissions);
}

void FScenoPluginPermissionGuard::UnregisterPlugin(const FString& PluginId)
{
	ScenoMarketInstallerPrivate::PermissionRegistry.Remove(PluginId);
}

bool FScenoPluginPermissionGuard::HasPermission(const FString& PluginId, const FString& Permission)
{
	const TArray<FString>* Declared = ScenoMarketInstallerPrivate::PermissionRegistry.Find(PluginId);
	return Declared != nullptr && Declared->Contains(Permission);
}

TArray<FString> FScenoPluginPermissionGuard::GetPermissions(const FString& PluginId)
{
	const TArray<FString>* Declared = ScenoMarketInstallerPrivate::PermissionRegistry.Find(PluginId);
	return Declared != nullptr ? *Declared : TArray<FString>();
}

void FScenoPluginPermissionGuard::Reset()
{
	ScenoMarketInstallerPrivate::PermissionRegistry.Reset();
}

FString FScenoPluginInstaller::GetDefaultInstallRoot()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectPluginsDir());
}

FString FScenoPluginInstaller::GetAuditLogPath()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ScenoMarket"), TEXT("install.log"));
}

void FScenoPluginInstaller::AppendAudit(const FString& Line)
{
	const FString Path = GetAuditLogPath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	FFileHelper::SaveStringToFile(Line + TEXT("\n"), *Path,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(),
		FILEWRITE_Append);
}

bool FScenoPluginInstaller::VerifyPackage(const FString& ArchivePath, const FString& ManifestJson,
	const FScenoInstallOptions& Options, FScenoPluginManifest& OutManifest,
	EScenoInstallError& OutErrorCode, FString& OutError)
{
	using namespace ScenoMarketInstallerPrivate;
	OutErrorCode = EScenoInstallError::None;
	OutError.Reset();

	FScenoPluginManifest Manifest;
	if (!FScenoPluginManifest::FromJson(ManifestJson, Manifest, OutError))
	{
		SetError(EScenoInstallError::InvalidManifest, OutError, OutErrorCode, OutError);
		return false;
	}
	if (!Manifest.Validate(OutError))
	{
		const bool bPermission = OutError.Contains(TEXT("permission"));
		SetError(bPermission ? EScenoInstallError::UnsupportedPermission : EScenoInstallError::InvalidManifest,
			OutError, OutErrorCode, OutError);
		return false;
	}

	FString ArchiveHex;
	if (!ScenoMarketCrypto::Sha256File(ArchivePath, ArchiveHex, OutError))
	{
		SetError(EScenoInstallError::IoError, OutError, OutErrorCode, OutError);
		return false;
	}

	FString DeclaredHex;
	if (!ScenoMarketCrypto::ParseHash(Manifest.Hash, DeclaredHex, OutError))
	{
		SetError(EScenoInstallError::InvalidManifest, OutError, OutErrorCode, OutError);
		return false;
	}
	if (!ArchiveHex.Equals(DeclaredHex, ESearchCase::IgnoreCase))
	{
		SetError(EScenoInstallError::HashMismatch,
			FString::Printf(TEXT("hash SHA-256 different : archive %s, manifeste %s"),
				*ArchiveHex, *DeclaredHex), OutErrorCode, OutError);
		return false;
	}

	for (const FString& Revoked : Options.RevokedHashes)
	{
		if (NormalizeHash(Revoked) == NormalizeHash(Manifest.Hash))
		{
			SetError(EScenoInstallError::Revoked,
				FString::Printf(TEXT("version revoquee : %s %s"), *Manifest.Id, *Manifest.Version),
				OutErrorCode, OutError);
			return false;
		}
	}

	if (Options.TrustedPublicKey.Num() != 32)
	{
		SetError(EScenoInstallError::MissingTrustedKey,
			TEXT("cle publique Ed25519 de confiance absente (32 octets attendus)"), OutErrorCode, OutError);
		return false;
	}

	TArray<uint8> Signature;
	if (!ScenoMarketCrypto::ParseSignature(Manifest.Signature, Signature, OutError))
	{
		SetError(EScenoInstallError::InvalidSignature, OutError, OutErrorCode, OutError);
		return false;
	}

	const FString Payload = Manifest.BuildSigningPayload();
	TArray<uint8> Utf8Payload;
	FTCHARToUTF8 PayloadUtf8(*Payload);
	Utf8Payload.Append(reinterpret_cast<const uint8*>(PayloadUtf8.Get()), PayloadUtf8.Length());
	if (!ScenoMarketCrypto::Ed25519Verify(Options.TrustedPublicKey, Utf8Payload, Signature))
	{
		SetError(EScenoInstallError::InvalidSignature,
			FString::Printf(TEXT("signature Ed25519 invalide pour %s %s"), *Manifest.Id, *Manifest.Version),
			OutErrorCode, OutError);
		return false;
	}

	if (!ScenoMarket::GetSdkVersion().IsCompatibleWith(Manifest.GetMinimumSdk()))
	{
		SetError(EScenoInstallError::SdkTooOld,
			FString::Printf(TEXT("plugin %s exige le SDK %s, SDK courant %s"),
				*Manifest.Id, *Manifest.MinSdk, *ScenoMarket::GetSdkVersionString()),
			OutErrorCode, OutError);
		return false;
	}

	OutManifest = Manifest;
	return true;
}

bool FScenoPluginInstaller::ReadArchiveFiles(const FString& ArchivePath, const FString& Entry,
	TArray<TPair<FString, TArray<uint8>>>& OutFiles, FString& OutResolvedEntry, FString& OutError)
{
	using namespace ScenoMarketInstallerPrivate;
#if !WITH_EDITOR
	OutError = TEXT("extraction ZIP disponible dans l'editeur uniquement");
	return false;
#else
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	IFileHandle* Handle = PlatformFile.OpenRead(*ArchivePath);
	if (Handle == nullptr)
	{
		OutError = FString::Printf(TEXT("archive illisible : %s"), *ArchivePath);
		return false;
	}

	FZipArchiveReader Reader(Handle);
	if (!Reader.IsValid())
	{
		OutError = TEXT("archive ZIP invalide (ZIP non compresse attendu)");
		return false;
	}

	TArray<FString> Names = Reader.GetFileNames();
	if (Names.Num() == 0 || Names.Num() > MaxArchiveFiles)
	{
		OutError = FString::Printf(TEXT("archive : %d entrees (limite %d)"), Names.Num(), MaxArchiveFiles);
		return false;
	}

	for (const FString& Name : Names)
	{
		if (!IsSafeEntry(Name))
		{
			OutError = FString::Printf(TEXT("archive : chemin interdit '%s'"), *Name);
			return false;
		}
	}

	FString Prefix;
	if (!Names.Contains(Entry))
	{
		FString Top;
		if (!Entry.Split(TEXT("/"), &Top, nullptr, ESearchCase::CaseSensitive, ESearchDir::FromStart))
		{
			OutError = FString::Printf(TEXT("archive : entree '%s' absente"), *Entry);
			return false;
		}
		const FString CandidatePrefix = Top + TEXT("/");
		for (const FString& Name : Names)
		{
			if (!Name.StartsWith(CandidatePrefix, ESearchCase::CaseSensitive))
			{
				OutError = FString::Printf(TEXT("archive : entree '%s' absente"), *Entry);
				return false;
			}
		}
		Prefix = CandidatePrefix;
	}

	OutResolvedEntry = Prefix.IsEmpty() ? Entry : Entry.Mid(Prefix.Len());
	if (!OutResolvedEntry.EndsWith(TEXT(".uplugin"), ESearchCase::CaseSensitive)
		|| OutResolvedEntry.Contains(TEXT("/")))
	{
		OutError = FString::Printf(TEXT("archive : le descripteur '%s' doit etre a la racine du plugin"), *OutResolvedEntry);
		return false;
	}

	int64 TotalBytes = 0;
	for (const FString& Name : Names)
	{
		if (Name.EndsWith(TEXT("/")))
		{
			continue;
		}

		const FString Relative = Prefix.IsEmpty() ? Name : Name.Mid(Prefix.Len());
		if (!IsSafeEntry(Relative))
		{
			OutError = FString::Printf(TEXT("archive : chemin interdit '%s'"), *Relative);
			return false;
		}

		TArray<uint8> Data;
		if (!Reader.TryReadFile(Name, Data))
		{
			OutError = FString::Printf(TEXT("archive : lecture impossible de '%s' (ZIP non compresse attendu)"), *Name);
			return false;
		}
		if (static_cast<int64>(Data.Num()) > MaxSingleFileBytes)
		{
			OutError = FString::Printf(TEXT("archive : fichier trop volumineux '%s'"), *Relative);
			return false;
		}
		TotalBytes += Data.Num();
		if (TotalBytes > MaxArchiveBytes)
		{
			OutError = TEXT("archive : taille decompressee superieure a la limite");
			return false;
		}
		OutFiles.Emplace(Relative, MoveTemp(Data));
	}
	return true;
#endif
}

FScenoInstallResult FScenoPluginInstaller::InstallArchive(const FString& ArchivePath,
	const FString& ManifestJson, const FScenoInstallOptions& Options)
{
	using namespace ScenoMarketInstallerPrivate;

	FScenoInstallResult Result;
	FScenoPluginManifest Manifest;
	if (!VerifyPackage(ArchivePath, ManifestJson, Options, Manifest, Result.Error, Result.ErrorMessage))
	{
		return Result;
	}

	TArray<TPair<FString, TArray<uint8>>> Files;
	FString ResolvedEntry;
	if (!ReadArchiveFiles(ArchivePath, Manifest.Entry, Files, ResolvedEntry, Result.ErrorMessage))
	{
		Result.Error = EScenoInstallError::UnsafeArchive;
		return Result;
	}

	const FString PluginName = FPaths::GetBaseFilename(ResolvedEntry);
	if (!IsValidPluginName(PluginName))
	{
		Result.Error = EScenoInstallError::UnsafeArchive;
		Result.ErrorMessage = FString::Printf(TEXT("nom de plugin invalide '%s'"), *PluginName);
		return Result;
	}

	const FString Root = Options.InstallRoot.IsEmpty() ? GetDefaultInstallRoot() : Options.InstallRoot;
	const FString Target = FPaths::Combine(Root, PluginName);
	if (!IsUnderRoot(Root, Target))
	{
		Result.Error = EScenoInstallError::UnsafeArchive;
		Result.ErrorMessage = TEXT("repertoire d'installation hors de la racine autorisee");
		return Result;
	}

	IFileManager& FileManager = IFileManager::Get();
	if (FileManager.DirectoryExists(*Target))
	{
		if (!Options.bAllowUpgrade)
		{
			Result.Error = EScenoInstallError::AlreadyInstalled;
			Result.ErrorMessage = FString::Printf(TEXT("plugin deja installe : %s"), *Target);
			return Result;
		}

		const FString ExistingManifestPath = FPaths::Combine(Target, TEXT("market.json"));
		FString ExistingJson;
		FScenoPluginManifest Existing;
		FString ExistingError;
		if (FFileHelper::LoadFileToString(ExistingJson, *ExistingManifestPath)
			&& FScenoPluginManifest::FromJson(ExistingJson, Existing, ExistingError)
			&& Existing.GetSemanticVersion().Compare(Manifest.GetSemanticVersion()) >= 0)
		{
			Result.Error = EScenoInstallError::AlreadyInstalled;
			Result.ErrorMessage = FString::Printf(TEXT("%s %s deja installe (version >= %s)"),
				*Manifest.Id, *Existing.Version, *Manifest.Version);
			return Result;
		}

		FileManager.DeleteDirectory(*Target, false, true);
	}

	if (!FileManager.MakeDirectory(*Root, true))
	{
		Result.Error = EScenoInstallError::IoError;
		Result.ErrorMessage = FString::Printf(TEXT("creation impossible de %s"), *Root);
		return Result;
	}

	const FString TempDir = FPaths::Combine(Root, FString::Printf(TEXT(".tmp-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits)));
	if (!FileManager.MakeDirectory(*TempDir, true))
	{
		Result.Error = EScenoInstallError::IoError;
		Result.ErrorMessage = FString::Printf(TEXT("creation impossible de %s"), *TempDir);
		return Result;
	}

	bool bExtracted = true;
	for (const TPair<FString, TArray<uint8>>& File : Files)
	{
		const FString Destination = FPaths::Combine(TempDir, File.Key);
		if (!IsUnderRoot(TempDir, Destination))
		{
			bExtracted = false;
			Result.ErrorMessage = FString::Printf(TEXT("archive : chemin hors destination '%s'"), *File.Key);
			break;
		}
		if (!FileManager.MakeDirectory(*FPaths::GetPath(Destination), true)
			|| !FFileHelper::SaveArrayToFile(File.Value, *Destination))
		{
			bExtracted = false;
			Result.ErrorMessage = FString::Printf(TEXT("ecriture impossible de '%s'"), *File.Key);
			break;
		}
	}

	const FString DescriptorPath = FPaths::Combine(TempDir, ResolvedEntry);
	if (bExtracted && !FileManager.FileExists(*DescriptorPath))
	{
		bExtracted = false;
		Result.ErrorMessage = FString::Printf(TEXT("archive : descripteur '%s' absent apres extraction"), *ResolvedEntry);
	}

	if (bExtracted)
	{
		bExtracted = FFileHelper::SaveStringToFile(Manifest.ToJson(),
			*FPaths::Combine(TempDir, TEXT("market.json")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	if (!bExtracted)
	{
		FileManager.DeleteDirectory(*TempDir, false, true);
		Result.Error = EScenoInstallError::IoError;
		return Result;
	}

	if (!FileManager.Move(*Target, *TempDir, true, true))
	{
		FileManager.DeleteDirectory(*TempDir, false, true);
		Result.Error = EScenoInstallError::IoError;
		Result.ErrorMessage = FString::Printf(TEXT("deplacement impossible de %s vers %s"), *TempDir, *Target);
		return Result;
	}

	FScenoPluginPermissionGuard::RegisterPlugin(Manifest.Id, Manifest.Permissions);

	if (Options.bWriteAuditLog)
	{
		const FString KeyFingerprint = ScenoMarketCrypto::Sha256Hex(Options.TrustedPublicKey).Left(16);
		AppendAudit(FString::Printf(TEXT("%s INSTALL id=%s version=%s hash=%s cle=%s nom=%s"),
			*FDateTime::UtcNow().ToIso8601(), *Manifest.Id, *Manifest.Version, *Manifest.Hash,
			*KeyFingerprint, *PluginName));
	}

	Result.bSuccess = true;
	Result.Error = EScenoInstallError::None;
	Result.InstalledPluginName = PluginName;
	Result.InstalledPath = Target;
	Result.Manifest = Manifest;
	return Result;
}

bool FScenoPluginInstaller::ActivateInstalledPlugin(const FString& PluginName, FString& OutError)
{
	IPluginManager& PluginManager = IPluginManager::Get();
	PluginManager.RefreshPluginsList();

	const TSharedPtr<IPlugin> Plugin = PluginManager.FindPlugin(PluginName);
	if (!Plugin.IsValid())
	{
		OutError = FString::Printf(TEXT("plugin '%s' introuvable apres installation"), *PluginName);
		return false;
	}
	if (!Plugin->GetDescriptor().bExplicitlyLoaded)
	{
		OutError = FString::Printf(
			TEXT("plugin '%s' sans ExplicitlyLoaded : redemarrage requis pour charger le module"), *PluginName);
		return false;
	}
	if (!PluginManager.MountExplicitlyLoadedPlugin(PluginName))
	{
		OutError = FString::Printf(TEXT("montage a chaud refuse pour '%s'"), *PluginName);
		return false;
	}

	FScenoExtensionManager& Extensions = FScenoExtensionManager::Get();
	FString RefreshError;
	Extensions.RefreshDiscoveredExtensions(&RefreshError);
	const FName ExtensionId(*PluginName);
	if (Extensions.GetDiscoveredExtensions().Contains(ExtensionId))
	{
		FString LoadError;
		if (!Extensions.LoadExtension(ExtensionId, &LoadError))
		{
			OutError = FString::Printf(TEXT("plugin monte mais extension inactive : %s"), *LoadError);
			return false;
		}
	}
	return true;
}

bool FScenoPluginInstaller::Uninstall(const FString& PluginName, const FString& InstallRoot, FString& OutError)
{
	using namespace ScenoMarketInstallerPrivate;

	if (!IsValidPluginName(PluginName))
	{
		OutError = FString::Printf(TEXT("nom de plugin invalide '%s'"), *PluginName);
		return false;
	}

	const FString Root = InstallRoot.IsEmpty() ? GetDefaultInstallRoot() : InstallRoot;
	const FString Target = FPaths::Combine(Root, PluginName);
	if (!IsUnderRoot(Root, Target) || !IFileManager::Get().DirectoryExists(*Target))
	{
		OutError = FString::Printf(TEXT("plugin non installe : %s"), *Target);
		return false;
	}

	FScenoExtensionManager& Extensions = FScenoExtensionManager::Get();
	const FName ExtensionId(*PluginName);
	if (Extensions.IsExtensionActive(ExtensionId))
	{
		FString UnloadError;
		if (!Extensions.UnloadExtension(ExtensionId, &UnloadError))
		{
			OutError = FString::Printf(TEXT("desactivation impossible : %s"), *UnloadError);
			return false;
		}
	}

	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName))
	{
		if (Plugin->GetDescriptor().bExplicitlyLoaded)
		{
			FText Reason;
			if (!IPluginManager::Get().UnmountExplicitlyLoadedPlugin(PluginName, &Reason, true))
			{
				OutError = Reason.IsEmpty()
					? FString::Printf(TEXT("dechargement du plugin '%s' refuse"), *PluginName)
					: Reason.ToString();
				return false;
			}
		}
	}

	FString ManifestJson;
	FScenoPluginManifest Manifest;
	FString ManifestError;
	const FString ManifestPath = FPaths::Combine(Target, TEXT("market.json"));
	if (FFileHelper::LoadFileToString(ManifestJson, *ManifestPath)
		&& FScenoPluginManifest::FromJson(ManifestJson, Manifest, ManifestError))
	{
		FScenoPluginPermissionGuard::UnregisterPlugin(Manifest.Id);
	}

	if (!IFileManager::Get().DeleteDirectory(*Target, false, true))
	{
		OutError = FString::Printf(TEXT("suppression impossible de %s"), *Target);
		return false;
	}

	AppendAudit(FString::Printf(TEXT("%s UNINSTALL nom=%s"), *FDateTime::UtcNow().ToIso8601(), *PluginName));
	return true;
}

TArray<FString> FScenoPluginInstaller::ListInstalled(const FString& InstallRoot)
{
	TArray<FString> Installed;
	const FString Root = InstallRoot.IsEmpty() ? GetDefaultInstallRoot() : InstallRoot;
	IFileManager::Get().IterateDirectory(*Root, [&Installed](const TCHAR* Path, bool bIsDirectory)
	{
		if (bIsDirectory && IFileManager::Get().FileExists(*FPaths::Combine(Path, TEXT("market.json"))))
		{
			Installed.Add(FPaths::GetCleanFilename(Path));
		}
		return true;
	});
	Installed.Sort();
	return Installed;
}
