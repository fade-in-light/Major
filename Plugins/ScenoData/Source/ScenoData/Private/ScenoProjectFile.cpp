// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoProjectFile.h"

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScenoDataLog.h"
#include "ScenoZip.h"

const TCHAR* FScenoProjectFile::DatabaseEntry = TEXT("project.db");
const TCHAR* FScenoProjectFile::AssetsPrefix = TEXT("assets/");

bool FScenoProjectFile::Save(const FString& ArchivePath, FScenoDatabase& Database,
	const TArray<FString>& AssetPaths, FString& OutError)
{
	if (!Database.IsOpen())
	{
		OutError = TEXT("sauvegarde impossible : base fermee");
		return false;
	}

	// Le fichier de base est ouvert en exclusif : on en prend une copie coherente (VACUUM INTO)
	// au lieu de le lire, puis on embarque cette copie.
	const FString SnapshotPath = ArchivePath + TEXT(".snapshot.db");
	if (!Database.CreateSnapshot(SnapshotPath, OutError))
	{
		return false;
	}

	TArray<ScenoZip::FEntry> Entries;

	ScenoZip::FEntry DatabaseEntryData;
	DatabaseEntryData.Name = DatabaseEntry;
	const bool bSnapshotRead = FFileHelper::LoadFileToArray(DatabaseEntryData.Data, *SnapshotPath);
	IFileManager::Get().Delete(*SnapshotPath, false, true, true);
	if (!bSnapshotRead)
	{
		OutError = FString::Printf(TEXT("lecture de la copie de base impossible : %s"), *SnapshotPath);
		return false;
	}
	Entries.Add(MoveTemp(DatabaseEntryData));

	for (const FString& AssetPath : AssetPaths)
	{
		ScenoZip::FEntry Asset;
		Asset.Name = FString(AssetsPrefix) + FPaths::GetCleanFilename(AssetPath);
		if (!FFileHelper::LoadFileToArray(Asset.Data, *AssetPath))
		{
			OutError = FString::Printf(TEXT("asset illisible : %s"), *AssetPath);
			return false;
		}
		Entries.Add(MoveTemp(Asset));
	}

	if (!ScenoZip::Write(ArchivePath, Entries, OutError))
	{
		return false;
	}

	UE_LOG(LogScenoData, Log, TEXT("[ScenoData] Projet sauvegarde : %s (%d entrees, %lld octets)"),
		*ArchivePath, Entries.Num(), IFileManager::Get().FileSize(*ArchivePath));
	return true;
}

bool FScenoProjectFile::Load(const FString& ArchivePath, const FString& DatabasePath,
	const FString& AssetsDirectory, FString& OutError)
{
	TArray<ScenoZip::FEntry> Entries;
	if (!ScenoZip::Read(ArchivePath, Entries, OutError))
	{
		return false;
	}

	const ScenoZip::FEntry* DatabaseEntryData = Entries.FindByPredicate(
		[](const ScenoZip::FEntry& Entry) { return Entry.Name.Equals(DatabaseEntry, ESearchCase::IgnoreCase); });
	if (DatabaseEntryData == nullptr)
	{
		OutError = FString::Printf(TEXT("archive sans %s : %s"), DatabaseEntry, *ArchivePath);
		return false;
	}

	if (!FFileHelper::SaveArrayToFile(DatabaseEntryData->Data, *DatabasePath))
	{
		OutError = FString::Printf(TEXT("ecriture de la base restauree impossible : %s"), *DatabasePath);
		return false;
	}

	for (const ScenoZip::FEntry& Entry : Entries)
	{
		if (!Entry.Name.StartsWith(AssetsPrefix, ESearchCase::IgnoreCase))
		{
			continue;
		}

		IFileManager::Get().MakeDirectory(*AssetsDirectory, true);
		const FString AssetPath = AssetsDirectory / Entry.Name.RightChop(FCString::Strlen(AssetsPrefix));
		if (!FFileHelper::SaveArrayToFile(Entry.Data, *AssetPath))
		{
			OutError = FString::Printf(TEXT("ecriture de l'asset restaure impossible : %s"), *AssetPath);
			return false;
		}
	}

	// Verification : une base restauree doit s'ouvrir et passer integrity_check.
	FScenoDatabase Verification;
	FString VerifyError;
	if (!Verification.Open(DatabasePath, VerifyError))
	{
		// L'ouverture migre et fait un quick_check : refus = base restauree inutilisable.
		Verification.Close();
		IFileManager::Get().Delete(*DatabasePath, false, true, true);
		OutError = FString::Printf(TEXT("base restauree refusee : %s"), *VerifyError);
		return false;
	}

	FString IntegrityError;
	const bool bIntegrityOk = Verification.RunIntegrityCheck(IntegrityError);
	Verification.Close();
	if (!bIntegrityOk)
	{
		IFileManager::Get().Delete(*DatabasePath, false, true, true);
		OutError = FString::Printf(TEXT("base restauree corrompue : %s"), *IntegrityError);
		return false;
	}

	UE_LOG(LogScenoData, Log, TEXT("[ScenoData] Projet restaure : %s -> %s"), *ArchivePath, *DatabasePath);
	return true;
}

bool FScenoProjectFile::ListFiles(const FString& ArchivePath, TArray<FString>& OutNames, FString& OutError)
{
	return ScenoZip::ListNames(ArchivePath, OutNames, OutError);
}
