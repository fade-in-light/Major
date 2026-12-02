// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "FScenoExtensionManager.h"
#include "FScenoServiceRegistry.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformMisc.h"
#include "Market/ScenoCrypto.h"
#include "Market/ScenoMarketTypes.h"
#include "Market/ScenoPluginInstaller.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS
#if WITH_EDITOR

#include "FileUtilities/ZipArchiveWriter.h"

namespace ScenoMarketTest
{
	/** Graine privee du vecteur de test RFC 8032 (test 1). */
	const TArray<uint8> RfcSeed = {
		0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4,
		0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60
	};

	const TArray<uint8> RfcPublic = {
		0xd7, 0x5a, 0x98, 0x01, 0x82, 0xb1, 0x0a, 0xb7, 0xd5, 0x4b, 0xfe, 0xd3, 0xc9, 0x64, 0x07, 0x3a,
		0x0e, 0xe1, 0x72, 0xf3, 0xda, 0xa6, 0x23, 0x25, 0xaf, 0x02, 0x1a, 0x68, 0xf7, 0x07, 0x51, 0x1a
	};

	TArray<uint8> Utf8(const FString& Text)
	{
		FTCHARToUTF8 Converter(*Text);
		return TArray<uint8>(reinterpret_cast<const uint8*>(Converter.Get()), Converter.Length());
	}

	bool CreateArchive(const FString& Path, const TArray<TPair<FString, FString>>& Files, FString& OutError)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path);
		if (Handle == nullptr)
		{
			OutError = FString::Printf(TEXT("creation impossible : %s"), *Path);
			return false;
		}

		FZipArchiveWriter Writer(Handle);
		for (const TPair<FString, FString>& File : Files)
		{
			const TArray<uint8> Bytes = Utf8(File.Value);
			Writer.AddFile(File.Key, Bytes, FDateTime::Now());
		}
		return true;
	}

	FString SampleDescriptor()
	{
		return TEXT("{\n\"FileVersion\":3,\n\"Version\":1,\n\"VersionName\":\"1.0.0\",\n")
			TEXT("\"FriendlyName\":\"Sample\",\n\"ExplicitlyLoaded\":true,\n")
			TEXT("\"Modules\":[{\"Name\":\"ScenoSamplePlugin\",\"Type\":\"Runtime\",\"LoadingPhase\":\"Default\"}]\n}\n");
	}

	FScenoPluginManifest MakeManifest(const FString& ArchivePath, const FString& Version = TEXT("1.0.0"),
		const FString& MinSdk = TEXT("1.0.0"), const TArray<FString>& Permissions = { TEXT("filesystem.project") })
	{
		FScenoPluginManifest Manifest;
		Manifest.Id = TEXT("com.studio.sample");
		Manifest.Name = TEXT("Sample Plugin");
		Manifest.Version = Version;
		Manifest.MinSdk = MinSdk;
		Manifest.Author = TEXT("Studio X");
		Manifest.Entry = TEXT("ScenoSamplePlugin.uplugin");
		Manifest.Permissions = Permissions;
		Manifest.Description = TEXT("Plugin de test du Marketplace");

		TArray<uint8> Bytes;
		FFileHelper::LoadFileToArray(Bytes, *ArchivePath);
		Manifest.Hash = ScenoMarketCrypto::FormatHash(ScenoMarketCrypto::Sha256Hex(Bytes));

		TArray<uint8> Signature;
		FString Error;
		ScenoMarketCrypto::Ed25519Sign(RfcSeed, Utf8(Manifest.BuildSigningPayload()), Signature, Error);
		Manifest.Signature = ScenoMarketCrypto::FormatSignature(Signature);
		return Manifest;
	}

	FString MakeRoot()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ScenoMarketTests"),
			FGuid::NewGuid().ToString(EGuidFormats::Digits));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMarketSemVerTest, "Sceno.Market.Manifest.SemVer",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMarketSemVerTest::RunTest(const FString& Parameters)
{
	FScenoSemanticVersion Version;
	TestTrue(TEXT("parse 1.2.3"), FScenoSemanticVersion::Parse(TEXT("1.2.3"), Version));
	TestEqual(TEXT("majeure"), Version.Major, 1);
	TestEqual(TEXT("mineure"), Version.Minor, 2);
	TestEqual(TEXT("patch"), Version.Patch, 3);
	TestFalse(TEXT("deux composantes refusees"), FScenoSemanticVersion::Parse(TEXT("1.2"), Version));
	TestFalse(TEXT("zero de tete refuse"), FScenoSemanticVersion::Parse(TEXT("01.2.3"), Version));
	TestFalse(TEXT("suffixe refuse"), FScenoSemanticVersion::Parse(TEXT("1.2.3-beta"), Version));

	FScenoSemanticVersion Sdk;
	FScenoSemanticVersion::Parse(TEXT("1.4.0"), Sdk);
	FScenoSemanticVersion Minimum;
	FScenoSemanticVersion::Parse(TEXT("1.2.0"), Minimum);
	TestTrue(TEXT("SDK 1.4 compatible avec min 1.2"), Sdk.IsCompatibleWith(Minimum));
	FScenoSemanticVersion TooHigh;
	FScenoSemanticVersion::Parse(TEXT("1.5.0"), TooHigh);
	TestFalse(TEXT("SDK 1.4 refuse min 1.5"), Sdk.IsCompatibleWith(TooHigh));
	FScenoSemanticVersion Major2;
	FScenoSemanticVersion::Parse(TEXT("2.0.0"), Major2);
	TestFalse(TEXT("majeure differente refusee"), Sdk.IsCompatibleWith(Major2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMarketCryptoTest, "Sceno.Market.Crypto.Ed25519",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMarketCryptoTest::RunTest(const FString& Parameters)
{
	using namespace ScenoMarketTest;

	const TArray<uint8> Abc = Utf8(TEXT("abc"));
	TestEqual(TEXT("SHA-256 abc"), ScenoMarketCrypto::Sha256Hex(Abc),
		FString(TEXT("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")));

	TArray<uint8> PublicKey;
	FString Error;
	TestTrue(TEXT("derivation cle publique"), ScenoMarketCrypto::Ed25519PublicFromPrivate(RfcSeed, PublicKey, Error));
	TestTrue(TEXT("cle publique RFC 8032"), PublicKey == RfcPublic);

	const TArray<uint8> EmptyMessage;
	TArray<uint8> Signature;
	TestTrue(TEXT("signature du message vide"), ScenoMarketCrypto::Ed25519Sign(RfcSeed, EmptyMessage, Signature, Error));
	FString SignatureHex;
	for (const uint8 Byte : Signature)
	{
		SignatureHex += FString::Printf(TEXT("%02x"), Byte);
	}
	TestEqual(TEXT("signature RFC 8032"), SignatureHex,
		FString(TEXT("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"))
			+ TEXT("5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"));
	TestTrue(TEXT("signature verifiee avec la cle derivee"),
		ScenoMarketCrypto::Ed25519Verify(PublicKey, EmptyMessage, Signature));
	TestTrue(TEXT("verification valide"), ScenoMarketCrypto::Ed25519Verify(RfcPublic, EmptyMessage, Signature));

	TArray<uint8> Tampered = Signature;
	Tampered[0] ^= 0x01;
	TestFalse(TEXT("signature alteree refusee"), ScenoMarketCrypto::Ed25519Verify(RfcPublic, EmptyMessage, Tampered));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMarketManifestTest, "Sceno.Market.Manifest.Validation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMarketManifestTest::RunTest(const FString& Parameters)
{
	using namespace ScenoMarketTest;

	const FString Root = MakeRoot();
	const FString Archive = FPaths::Combine(Root, TEXT("sample.zip"));
	FString Error;
	TestTrue(TEXT("archive de test"), CreateArchive(Archive,
		{ { TEXT("ScenoSamplePlugin.uplugin"), SampleDescriptor() }, { TEXT("README.txt"), TEXT("sample") } }, Error));

	FScenoPluginManifest Manifest = MakeManifest(Archive);
	TestTrue(TEXT("manifeste valide"), Manifest.Validate(Error));

	FScenoPluginManifest Parsed;
	TestTrue(TEXT("parse JSON"), FScenoPluginManifest::FromJson(Manifest.ToJson(), Parsed, Error));
	TestEqual(TEXT("id conserve"), Parsed.Id, Manifest.Id);
	TestEqual(TEXT("signature conservee"), Parsed.Signature, Manifest.Signature);

	FScenoPluginManifest BadId = Manifest;
	BadId.Id = TEXT("Studio.LaserPack");
	TestFalse(TEXT("id majuscule refuse"), BadId.Validate(Error));

	FScenoPluginManifest BadPermission = Manifest;
	BadPermission.Permissions = { TEXT("kernel.root") };
	TestFalse(TEXT("permission inconnue refusee"), BadPermission.Validate(Error));
	TestTrue(TEXT("message de permission"), Error.Contains(TEXT("permission")));

	FScenoPluginManifest BadEntry = Manifest;
	BadEntry.Entry = TEXT("../outside.uplugin");
	TestFalse(TEXT("entree dangereuse refusee"), BadEntry.Validate(Error));

	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMarketInstallTest, "Sceno.Market.Install.Signed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMarketInstallTest::RunTest(const FString& Parameters)
{
	using namespace ScenoMarketTest;

	const FString Root = MakeRoot();
	const FString Archive = FPaths::Combine(Root, TEXT("sample.zip"));
	FString Error;
	TestTrue(TEXT("archive de test"), CreateArchive(Archive,
		{ { TEXT("ScenoSamplePlugin.uplugin"), SampleDescriptor() }, { TEXT("README.txt"), TEXT("sample plugin") } }, Error));

	FScenoPluginManifest Manifest = MakeManifest(Archive);
	FScenoInstallOptions Options;
	Options.InstallRoot = FPaths::Combine(Root, TEXT("Plugins"));
	Options.TrustedPublicKey = RfcPublic;
	Options.bWriteAuditLog = false;

	FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(Archive, Manifest.ToJson(), Options);
	TestTrue(FString::Printf(TEXT("installation signee : %s"), *Result.ErrorMessage), Result.bSuccess);
	TestEqual(TEXT("nom installe"), Result.InstalledPluginName, FString(TEXT("ScenoSamplePlugin")));
	TestTrue(TEXT("descripteur extrait"), IFileManager::Get().FileExists(
		*FPaths::Combine(Result.InstalledPath, TEXT("ScenoSamplePlugin.uplugin"))));
	TestTrue(TEXT("readme extrait"), IFileManager::Get().FileExists(
		*FPaths::Combine(Result.InstalledPath, TEXT("README.txt"))));
	TestTrue(TEXT("manifeste installe"), IFileManager::Get().FileExists(
		*FPaths::Combine(Result.InstalledPath, TEXT("market.json"))));

	TestTrue(TEXT("permission declaree accordee"),
		FScenoPluginPermissionGuard::HasPermission(Manifest.Id, TEXT("filesystem.project")));
	TestFalse(TEXT("permission non declaree bloquee"),
		FScenoPluginPermissionGuard::HasPermission(Manifest.Id, TEXT("network.udp")));
	TestTrue(TEXT("plugin liste"), FScenoPluginInstaller::ListInstalled(Options.InstallRoot).Contains(TEXT("ScenoSamplePlugin")));

	TestFalse(TEXT("reinstallation refusee"),
		FScenoPluginInstaller::InstallArchive(Archive, Manifest.ToJson(), Options).bSuccess);

	FString UninstallError;
	TestTrue(TEXT("desinstallation"), FScenoPluginInstaller::Uninstall(TEXT("ScenoSamplePlugin"), Options.InstallRoot, UninstallError));
	TestFalse(TEXT("repertoire supprime"), IFileManager::Get().DirectoryExists(*Result.InstalledPath));
	TestFalse(TEXT("permission retiree"), FScenoPluginPermissionGuard::HasPermission(Manifest.Id, TEXT("filesystem.project")));

	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMarketRejectTest, "Sceno.Market.Install.Rejections",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMarketRejectTest::RunTest(const FString& Parameters)
{
	using namespace ScenoMarketTest;

	const FString Root = MakeRoot();
	const FString Archive = FPaths::Combine(Root, TEXT("sample.zip"));
	FString Error;
	TestTrue(TEXT("archive de test"), CreateArchive(Archive,
		{ { TEXT("ScenoSamplePlugin.uplugin"), SampleDescriptor() } }, Error));

	FScenoInstallOptions Options;
	Options.InstallRoot = FPaths::Combine(Root, TEXT("Plugins"));
	Options.TrustedPublicKey = RfcPublic;
	Options.bWriteAuditLog = false;

	{
		FScenoPluginManifest Manifest = MakeManifest(Archive);
		TArray<uint8> ZeroSignature;
		ZeroSignature.SetNumZeroed(64);
		Manifest.Signature = ScenoMarketCrypto::FormatSignature(ZeroSignature);
		const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(Archive, Manifest.ToJson(), Options);
		TestEqual(TEXT("signature invalide : code"), static_cast<int32>(Result.Error),
			static_cast<int32>(EScenoInstallError::InvalidSignature));
		TestTrue(TEXT("signature invalide : message"), Result.ErrorMessage.Contains(TEXT("signature")));
	}

	{
		FScenoPluginManifest Manifest = MakeManifest(Archive);
		Manifest.Hash = ScenoMarketCrypto::FormatHash(FString::ChrN(64, TEXT('0')));
		const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(Archive, Manifest.ToJson(), Options);
		TestEqual(TEXT("hash invalide : code"), static_cast<int32>(Result.Error),
			static_cast<int32>(EScenoInstallError::HashMismatch));
	}

	{
		FScenoPluginManifest Manifest = MakeManifest(Archive, TEXT("1.0.0"), TEXT("2.0.0"));
		const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(Archive, Manifest.ToJson(), Options);
		TestEqual(TEXT("SDK trop ancien : code"), static_cast<int32>(Result.Error),
			static_cast<int32>(EScenoInstallError::SdkTooOld));
		TestTrue(TEXT("SDK trop ancien : message"), Result.ErrorMessage.Contains(TEXT("SDK")));
	}

	{
		FScenoPluginManifest Manifest = MakeManifest(Archive);
		FScenoInstallOptions RevokedOptions = Options;
		RevokedOptions.RevokedHashes = { Manifest.Hash };
		const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(Archive, Manifest.ToJson(), RevokedOptions);
		TestEqual(TEXT("version revoquee : code"), static_cast<int32>(Result.Error),
			static_cast<int32>(EScenoInstallError::Revoked));
	}

	{
		FScenoPluginManifest Manifest = MakeManifest(Archive);
		Manifest.Permissions = { TEXT("root.everything") };
		const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(Archive, Manifest.ToJson(), Options);
		TestEqual(TEXT("permission inconnue : code"), static_cast<int32>(Result.Error),
			static_cast<int32>(EScenoInstallError::UnsupportedPermission));
	}

	{
		const FString EvilArchive = FPaths::Combine(Root, TEXT("evil.zip"));
		FString ArchiveError;
		TestTrue(TEXT("archive Piege"), CreateArchive(EvilArchive,
			{ { TEXT("ScenoSamplePlugin.uplugin"), SampleDescriptor() }, { TEXT("../evil.txt"), TEXT("oops") } },
			ArchiveError));
		FScenoPluginManifest Manifest = MakeManifest(EvilArchive);
		const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(EvilArchive, Manifest.ToJson(), Options);
		TestEqual(TEXT("chemin interdit : code"), static_cast<int32>(Result.Error),
			static_cast<int32>(EScenoInstallError::UnsafeArchive));
		TestFalse(TEXT("evil.txt non ecrit"), IFileManager::Get().FileExists(
			*FPaths::Combine(Root, TEXT("evil.txt"))));
	}

	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMarketCatalogTest, "Sceno.Market.Catalog.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMarketCatalogTest::RunTest(const FString& Parameters)
{
	const FString Json = TEXT(R"({
		"sdkVersion": "1.0.0",
		"plugins": [
			{"id":"com.studio.pack","name":"Pack","version":"1.0.0","author":"Studio","minSdk":"1.0.0",
			 "hash":"sha256:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
			 "downloadUrl":"/api/packages/com.studio.pack/1.0.0","description":"v1"},
			{"id":"com.studio.pack","name":"Pack","version":"1.2.0","author":"Studio","minSdk":"1.0.0",
			 "hash":"sha256:bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
			 "downloadUrl":"/api/packages/com.studio.pack/1.2.0","description":"v2"},
			{"id":"com.studio.pack","name":"Pack","version":"2.0.0","author":"Studio","minSdk":"2.0.0",
			 "hash":"sha256:cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc",
			 "downloadUrl":"/api/packages/com.studio.pack/2.0.0","description":"v3"}
		]
	})");

	FScenoMarketplaceCatalog Catalog;
	FString Error;
	TestTrue(FString::Printf(TEXT("parse catalogue : %s"), *Error),
		FScenoMarketplaceCatalog::Parse(Json, Catalog, Error));
	TestEqual(TEXT("trois entrees"), Catalog.Entries.Num(), 3);

	const FScenoMarketplaceEntry* Latest = Catalog.FindLatestCompatible(TEXT("com.studio.pack"));
	TestTrue(TEXT("version compatible trouvee"), Latest != nullptr);
	if (Latest != nullptr)
	{
		TestEqual(TEXT("derniere version compatible"), Latest->Version, FString(TEXT("1.2.0")));
	}
	TestEqual(TEXT("toutes les versions"), Catalog.FindAll(TEXT("com.studio.pack")).Num(), 3);

	FScenoMarketplaceCatalog Bad;
	TestFalse(TEXT("catalogue sans plugins refuse"),
		FScenoMarketplaceCatalog::Parse(TEXT("{\"sdkVersion\":\"1.0.0\"}"), Bad, Error));
	return true;
}

/**
 * Installation reelle d'un plugin compile, monte a chaud et active dans le processus courant.
 * Conditionne par trois variables d'environnement produites par package_demo.py :
 *   SCENO_MARKET_DEMO_ARCHIVE, SCENO_MARKET_DEMO_MANIFEST, SCENO_MARKET_DEMO_PUBKEY
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMarketHotInstallTest, "Sceno.Market.Install.HotLoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMarketHotInstallTest::RunTest(const FString& Parameters)
{
	const FString ArchivePath = FPlatformMisc::GetEnvironmentVariable(TEXT("SCENO_MARKET_DEMO_ARCHIVE"));
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("SCENO_MARKET_DEMO_MANIFEST"));
	const FString PublicKeyPath = FPlatformMisc::GetEnvironmentVariable(TEXT("SCENO_MARKET_DEMO_PUBKEY"));
	if (ArchivePath.IsEmpty() || ManifestPath.IsEmpty() || PublicKeyPath.IsEmpty())
	{
		AddWarning(TEXT("paquet demo absent (variables SCENO_MARKET_DEMO_*) : test ignore."));
		return true;
	}

	FString ManifestJson;
	FString PublicKeyText;
	if (!FFileHelper::LoadFileToString(ManifestJson, *ManifestPath)
		|| !FFileHelper::LoadFileToString(PublicKeyText, *PublicKeyPath))
	{
		AddError(TEXT("manifeste ou cle publique illisible"));
		return false;
	}
	PublicKeyText.TrimStartAndEndInline();

	TArray<uint8> PublicKey;
	if (!FBase64::Decode(PublicKeyText, PublicKey) || PublicKey.Num() != 32)
	{
		AddError(TEXT("cle publique Ed25519 invalide (32 octets base64 attendus)"));
		return false;
	}

	FScenoInstallOptions Options;
	Options.InstallRoot = FScenoPluginInstaller::GetDefaultInstallRoot();
	Options.TrustedPublicKey = PublicKey;
	Options.bWriteAuditLog = true;

	const FString Target = FPaths::Combine(Options.InstallRoot, TEXT("ScenoMarketDemo"));
	if (IFileManager::Get().DirectoryExists(*Target))
	{
		FString CleanupError;
		TestTrue(FString::Printf(TEXT("nettoyage installation precedente : %s"), *CleanupError),
			FScenoPluginInstaller::Uninstall(TEXT("ScenoMarketDemo"), Options.InstallRoot, CleanupError));
	}

	const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(ArchivePath, ManifestJson, Options);
	TestTrue(FString::Printf(TEXT("installation signee : %s"), *Result.ErrorMessage), Result.bSuccess);
	if (!Result.bSuccess)
	{
		return false;
	}

	TestTrue(TEXT("descripteur extrait"), IFileManager::Get().FileExists(
		*FPaths::Combine(Target, TEXT("ScenoMarketDemo.uplugin"))));
	TestTrue(TEXT("binaire extrait"), IFileManager::Get().FileExists(
		*FPaths::Combine(Target, TEXT("Binaries/Win64/UnrealEditor-ScenoMarketDemo.dll"))));
	TestTrue(TEXT("manifeste de marche extrait"), IFileManager::Get().FileExists(
		*FPaths::Combine(Target, TEXT("market.json"))));

	FScenoExtensionManager& Manager = FScenoExtensionManager::Get();
	Manager.Initialize();
	TestFalse(TEXT("extension inactive avant montage"),
		Manager.IsExtensionActive(TEXT("ScenoMarketDemo")));

	FString ActivateError;
	const bool bActivated = FScenoPluginInstaller::ActivateInstalledPlugin(TEXT("ScenoMarketDemo"), ActivateError);
	TestTrue(FString::Printf(TEXT("montage et activation a chaud : %s"), *ActivateError), bActivated);
	TestTrue(TEXT("extension active sans redemarrage"),
		Manager.IsExtensionActive(TEXT("ScenoMarketDemo")));
	TestTrue(TEXT("service publie par le code installe"),
		Manager.GetServiceRegistry().Contains(TEXT("ScenoMarketDemo.Service")));

	FString UninstallError;
	TestTrue(FString::Printf(TEXT("desinstallation : %s"), *UninstallError),
		FScenoPluginInstaller::Uninstall(TEXT("ScenoMarketDemo"), Options.InstallRoot, UninstallError));
	TestFalse(TEXT("extension inactive apres desinstallation"),
		Manager.IsExtensionActive(TEXT("ScenoMarketDemo")));
	TestFalse(TEXT("repertoire supprime"), IFileManager::Get().DirectoryExists(*Target));
	return true;
}

#endif
#endif
