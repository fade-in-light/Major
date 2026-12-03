// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#include "Db/ScenoDatabase.h"
#include "Db/ScenoTransaction.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoInventoryRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "ScenoDataLog.h"
#include "ScenoProjectFile.h"

namespace
{
	/** Statistiques de latence (ms) d'une serie de mesures. */
	struct FScenoLatencyStats
	{
		double MeanMs = 0.0;
		double P99Ms = 0.0;
		double MaxMs = 0.0;
	};

	void ExitWhenDone()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	FString GetBenchDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData");
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	FString FreshDatabasePath(const TCHAR* Name)
	{
		const FString Path = GetBenchDirectory() / FString::Printf(TEXT("%s.db"), Name);
		IFileManager::Get().Delete(*Path, false, true, true);
		IFileManager::Get().Delete(*(Path + TEXT("-wal")), false, true, true);
		IFileManager::Get().Delete(*(Path + TEXT("-shm")), false, true, true);
		return Path;
	}

	FScenoLatencyStats ComputeStats(TArray<double> Samples)
	{
		FScenoLatencyStats Stats;
		if (Samples.Num() == 0)
		{
			return Stats;
		}

		Samples.Sort();
		double Sum = 0.0;
		for (const double Sample : Samples)
		{
			Sum += Sample;
		}

		const int32 P99Index = FMath::Clamp(FMath::FloorToInt(Samples.Num() * 0.99f), 0, Samples.Num() - 1);
		Stats.MeanMs = Sum / Samples.Num();
		Stats.P99Ms = Samples[P99Index];
		Stats.MaxMs = Samples.Last();
		return Stats;
	}

	FScenoFixture MakeFixture(const FString& ProjectId, const FString& LayerId, const FString& TypeId, int32 Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TypeId;
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1 + (Index / 512);
		Fixture.Address = 1 + (Index % 512);
		Fixture.Location = FVector(Index * 10.0, (Index % 20) * 50.0, 300.0);
		Fixture.Rotation = FRotator(0.0, Index * 3.0, 0.0);
		return Fixture;
	}

	bool CreateBaseRecords(FScenoDatabase& Database, FScenoProject& OutProject, FScenoLayer& OutLayer, FString& OutTypeId)
	{
		FScenoProjectRepo Projects(Database);
		OutProject.Name = TEXT("Banc etape 11");
		if (!Projects.Create(OutProject))
		{
			return false;
		}

		FScenoLayerRepo Layers(Database);
		OutLayer.ProjectId = OutProject.Id;
		OutLayer.Name = TEXT("Parc");
		OutLayer.SortOrder = 1;
		if (!Layers.Create(OutLayer))
		{
			return false;
		}

		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.basic-wash");
		Type.Name = TEXT("Basic Wash");
		Type.Manufacturer = TEXT("Sceno");
		Type.Footprint = 16;
		Type.ModesJson = TEXT("[{\"name\":\"Basic\",\"footprint\":16}]");

		FScenoFixtureRepo Fixtures(Database);
		if (Database.GetSchemaVersion() < 11)
		{
			// Banc de migration ouvert en v1 : ecrire le type avec les seules colonnes de
			// l'epoque, sinon l'insert reference des colonnes pas encore migrees.
			const FString Sql = FString::Printf(
				TEXT("INSERT INTO fixture_type (id, name, manufacturer, gdtf_blob, footprint, modes_json) ")
				TEXT("VALUES ('%s', '%s', '%s', NULL, %d, '%s');"),
				*Type.Id, *Type.Name, *Type.Manufacturer, Type.Footprint, *Type.ModesJson);
			if (!Database.GetHandle().Execute(*Sql))
			{
				return false;
			}
			OutTypeId = Type.Id;
			return true;
		}
		if (!Fixtures.UpsertType(Type))
		{
			return false;
		}

		OutTypeId = Type.Id;
		return true;
	}

	TArray<FScenoFixture> BuildFixtures(const FString& ProjectId, const FString& LayerId, const FString& TypeId, int32 Count)
	{
		TArray<FScenoFixture> Fixtures;
		Fixtures.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Fixtures.Add(MakeFixture(ProjectId, LayerId, TypeId, Index));
		}
		return Fixtures;
	}

	/** Ecriture + relecture sur 10 000 fixtures, sur une puis deux connexions. */
	void RunDataBench(int32 FixtureCount)
	{
		FixtureCount = FMath::Max(FixtureCount, 1);

		FScenoDatabase Database;
		FString Error;
		const FString Path = FreshDatabasePath(TEXT("bench"));

		const double OpenStart = FPlatformTime::Seconds();
		if (!Database.Open(Path, Error))
		{
			UE_LOG(LogScenoData, Error, TEXT("[ScenoData] BANC echec ouverture : %s"), *Error);
			ExitWhenDone();
			return;
		}
		const double OpenMs = (FPlatformTime::Seconds() - OpenStart) * 1000.0;

		FScenoProject Project;
		FScenoLayer Layer;
		FString TypeId;
		if (!CreateBaseRecords(Database, Project, Layer, TypeId))
		{
			UE_LOG(LogScenoData, Error, TEXT("[ScenoData] BANC echec creation du projet."));
			ExitWhenDone();
			return;
		}

		FScenoFixtureRepo Repo(Database);
		TArray<FScenoFixture> Fixtures = BuildFixtures(Project.Id, Layer.Id, TypeId, FixtureCount);

		int32 Inserted = 0;
		const double InsertStart = FPlatformTime::Seconds();
		const bool bInsertOk = Repo.InsertBatch(Fixtures, Inserted);
		const double InsertMs = (FPlatformTime::Seconds() - InsertStart) * 1000.0;

		const int32 Count = Repo.CountByProject(Project.Id);

		// Meme connexion : UPDATE puis SELECT par identifiant.
		TArray<double> SameConnection;
		SameConnection.Reserve(200);
		for (int32 Iteration = 0; Iteration < 200; ++Iteration)
		{
			FScenoFixture& Fixture = Fixtures[Iteration % Fixtures.Num()];
			Fixture.Address = 1 + ((Fixture.Address) % 512);

			const double Start = FPlatformTime::Seconds();
			Repo.Update(Fixture);
			FScenoFixture ReadBack;
			Repo.GetById(Fixture.Id, ReadBack);
			SameConnection.Add((FPlatformTime::Seconds() - Start) * 1000.0);
		}

		// Deux connexions : l'ecriture doit etre visible en lecture immediatement (WAL).
		FScenoDatabase Reader;
		FString ReaderError;
		const bool bReaderOk = Reader.Open(Path, ReaderError);

		TArray<double> CrossConnection;
		CrossConnection.Reserve(200);
		int32 CrossHits = 0;
		if (bReaderOk)
		{
			FScenoFixtureRepo ReaderRepo(Reader);
			for (int32 Iteration = 0; Iteration < 200; ++Iteration)
			{
				FScenoFixture& Fixture = Fixtures[Iteration % Fixtures.Num()];
				Fixture.Address = 1 + ((Fixture.Address + 7) % 512);

				const double Start = FPlatformTime::Seconds();
				Repo.Update(Fixture);
				FScenoFixture ReadBack;
				if (ReaderRepo.GetById(Fixture.Id, ReadBack))
				{
					++CrossHits;
				}
				CrossConnection.Add((FPlatformTime::Seconds() - Start) * 1000.0);
			}
		}
		else
		{
			UE_LOG(LogScenoData, Error, TEXT("[ScenoData] BANC seconde connexion indisponible : %s"), *ReaderError);
		}

		const FScenoLatencyStats SameStats = ComputeStats(SameConnection);
		const FScenoLatencyStats CrossStats = ComputeStats(CrossConnection);
		const int64 FileBytes = IFileManager::Get().FileSize(*Path);
		const int32 AtAddress = Repo.CountAtAddress(1, 1);
		const FString JournalMode = Database.GetPragmaValue(TEXT("journal_mode"));
		const FString ForeignKeys = Database.GetPragmaValue(TEXT("foreign_keys"));

		UE_LOG(LogScenoData, Display,
			TEXT("[ScenoData] BANC RESULTAT fixtures=%d inserees=%d reussite=%s ouverture=%.1fms insertion=%.1fms debit=%.0f/s ")
			TEXT("maj_lecture_meme_connexion=%.3f/%.3f/%.3fms maj_lecture_deux_connexions=%.3f/%.3f/%.3fms lectures_croisees=%d ")
			TEXT("fichier=%lldo journal=%s foreign_keys=%s canal_1_1=%d"),
			FixtureCount, Inserted, bInsertOk ? TEXT("oui") : TEXT("non"), OpenMs, InsertMs,
			InsertMs > 0.0 ? Inserted / (InsertMs / 1000.0) : 0.0,
			SameStats.MeanMs, SameStats.P99Ms, SameStats.MaxMs,
			CrossStats.MeanMs, CrossStats.P99Ms, CrossStats.MaxMs, CrossHits,
			FileBytes, *JournalMode, *ForeignKeys, AtAddress);

		Database.Close();
		ExitWhenDone();
	}

	/** Import d'une liste de fixtures dans une seule transaction (cible : 50 < 100 ms). */
	void RunImportBench(int32 FixtureCount)
	{
		FixtureCount = FMath::Max(FixtureCount, 1);

		FScenoDatabase Database;
		FString Error;
		const FString Path = FreshDatabasePath(TEXT("import"));
		if (!Database.Open(Path, Error))
		{
			UE_LOG(LogScenoData, Error, TEXT("[ScenoData] IMPORT echec ouverture : %s"), *Error);
			ExitWhenDone();
			return;
		}

		FScenoProject Project;
		FScenoLayer Layer;
		FString TypeId;
		CreateBaseRecords(Database, Project, Layer, TypeId);

		FScenoFixtureRepo Repo(Database);
		TArray<FScenoFixture> Fixtures = BuildFixtures(Project.Id, Layer.Id, TypeId, FixtureCount);

		int32 Inserted = 0;
		const double Start = FPlatformTime::Seconds();
		const bool bOk = Repo.InsertBatch(Fixtures, Inserted);
		const double ImportMs = (FPlatformTime::Seconds() - Start) * 1000.0;

		UE_LOG(LogScenoData, Display,
			TEXT("[ScenoData] IMPORT RESULTAT fixtures=%d inserees=%d reussite=%s duree=%.2fms transactions=1"),
			FixtureCount, Inserted, bOk ? TEXT("oui") : TEXT("non"), ImportMs);

		Database.Close();
		ExitWhenDone();
	}

	/** Sauvegarde .sceno puis restauration, avec verification d'integrite. */
	void RunBackupBench()
	{
		const FString Directory = GetBenchDirectory();
		const FString Path = FreshDatabasePath(TEXT("backup"));

		FScenoDatabase Database;
		FString Error;
		if (!Database.Open(Path, Error))
		{
			UE_LOG(LogScenoData, Error, TEXT("[ScenoData] SAUVEGARDE echec ouverture : %s"), *Error);
			ExitWhenDone();
			return;
		}

		FScenoProject Project;
		FScenoLayer Layer;
		FString TypeId;
		CreateBaseRecords(Database, Project, Layer, TypeId);

		FScenoFixtureRepo Repo(Database);
		TArray<FScenoFixture> Fixtures = BuildFixtures(Project.Id, Layer.Id, TypeId, 1000);
		int32 Inserted = 0;
		Repo.InsertBatch(Fixtures, Inserted);

		FScenoCableRepo Cables(Database);
		FScenoCable Cable;
		Cable.ProjectId = Project.Id;
		Cable.FromFixture = Fixtures[0].Id;
		Cable.ToFixture = Fixtures[1].Id;
		Cable.Connector = TEXT("XLR5");
		Cable.LengthM = 12.5;
		Cables.Create(Cable);

		FScenoInventoryRepo Inventory(Database);
		FScenoInventoryItem Item;
		Item.ProjectId = Project.Id;
		Item.TypeId = TypeId;
		Item.Quantity = 24;
		Item.Owner = TEXT("Sceno");
		Item.DailyRate = 18.0;
		Inventory.Create(Item);

		// Un asset a embarquer dans l'archive.
		const FString AssetPath = Directory / TEXT("sample.gdtf");
		TArray<uint8> AssetData;
		AssetData.SetNumUninitialized(4096);
		for (int32 Index = 0; Index < AssetData.Num(); ++Index)
		{
			AssetData[Index] = static_cast<uint8>(Index * 31);
		}
		FFileHelper::SaveArrayToFile(AssetData, *AssetPath);

		const FString ArchivePath = Directory / TEXT("backup.sceno");
		IFileManager::Get().Delete(*ArchivePath, false, true, true);

		FString SaveError;
		const double SaveStart = FPlatformTime::Seconds();
		const bool bSaved = FScenoProjectFile::Save(ArchivePath, Database, { AssetPath }, SaveError);
		const double SaveMs = (FPlatformTime::Seconds() - SaveStart) * 1000.0;

		TArray<FString> EntryNames;
		FString ListError;
		const bool bListed = FScenoProjectFile::ListFiles(ArchivePath, EntryNames, ListError);

		const FString RestoredPath = FreshDatabasePath(TEXT("restored"));
		const FString RestoredAssets = Directory / TEXT("restored-assets");
		IFileManager::Get().DeleteDirectory(*RestoredAssets, false, true);

		FString LoadError;
		const double LoadStart = FPlatformTime::Seconds();
		const bool bLoaded = FScenoProjectFile::Load(ArchivePath, RestoredPath, RestoredAssets, LoadError);
		const double LoadMs = (FPlatformTime::Seconds() - LoadStart) * 1000.0;

		int32 RestoredFixtures = 0;
		int32 RestoredCables = 0;
		int32 RestoredInventory = 0;
		bool bRestoredIntegrity = false;
		if (bLoaded)
		{
			FScenoDatabase Restored;
			FString RestoredError;
			if (Restored.Open(RestoredPath, RestoredError))
			{
				FScenoFixtureRepo RestoredRepo(Restored);
				RestoredFixtures = RestoredRepo.CountByProject(Project.Id);

				FScenoCableRepo RestoredCablesRepo(Restored);
				TArray<FScenoCable> RestoredCableList;
				RestoredCables = RestoredCablesRepo.ListByProject(Project.Id, RestoredCableList);

				FScenoInventoryRepo RestoredInventoryRepo(Restored);
				TArray<FScenoInventoryItem> RestoredItems;
				RestoredInventory = RestoredInventoryRepo.ListByProject(Project.Id, RestoredItems);

				FString IntegrityError;
				bRestoredIntegrity = Restored.RunIntegrityCheck(IntegrityError);
				Restored.Close();
			}
			else
			{
				UE_LOG(LogScenoData, Error, TEXT("[ScenoData] SAUVEGARDE base restauree illisible : %s"), *RestoredError);
			}
		}

		FString Names;
		for (const FString& Name : EntryNames)
		{
			Names += Names.IsEmpty() ? Name : TEXT(", ") + Name;
		}

		UE_LOG(LogScenoData, Display,
			TEXT("[ScenoData] SAUVEGARDE RESULTAT archive=%s entrees=%s sauvegarde=%s %.1fms taille=%lldo ")
			TEXT("restauration=%s %.1fms verif_integrite=%s fixtures=%d cables=%d inventaire=%d assets=%d"),
			bSaved ? TEXT("ok") : *SaveError,
			bListed ? *Names : TEXT("illisible"),
			bSaved ? TEXT("oui") : TEXT("non"), SaveMs,
			IFileManager::Get().FileSize(*ArchivePath),
			bLoaded ? TEXT("oui") : *LoadError, LoadMs,
			bRestoredIntegrity ? TEXT("ok") : TEXT("echec"),
			RestoredFixtures, RestoredCables, RestoredInventory,
			IFileManager::Get().DirectoryExists(*RestoredAssets) ? 1 : 0);

		Database.Close();
		ExitWhenDone();
	}

	/** Migration v1 -> version logiciel : donnees conservees, colonnes ajoutees ; version superieure refusee. */
	void RunMigrationBench()
	{
		FScenoDatabase Database;
		FString Error;
		const FString Path = FreshDatabasePath(TEXT("migration"));

		if (!Database.OpenAtVersion(Path, 1, Error))
		{
			UE_LOG(LogScenoData, Error, TEXT("[ScenoData] MIGRATION echec ouverture v1 : %s"), *Error);
			ExitWhenDone();
			return;
		}

		const int32 VersionBefore = Database.GetSchemaVersion();

		FScenoProject Project;
		FScenoLayer Layer;
		FString TypeId;
		CreateBaseRecords(Database, Project, Layer, TypeId);

		FScenoFixtureRepo Repo(Database);
		TArray<FScenoFixture> Fixtures = BuildFixtures(Project.Id, Layer.Id, TypeId, 25);
		int32 Inserted = 0;
		Repo.InsertBatch(Fixtures, Inserted);
		const int32 CountBefore = Repo.CountByProject(Project.Id);

		const double Start = FPlatformTime::Seconds();
		const bool bMigrated = Database.Migrate(Error);
		const double MigrateMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		const int32 VersionAfter = Database.GetSchemaVersion();

		const int32 CountAfter = Repo.CountByProject(Project.Id);

		FScenoInventoryRepo Inventory(Database);
		FScenoInventoryItem Item;
		Item.ProjectId = Project.Id;
		Item.TypeId = TypeId;
		Item.Quantity = 4;
		const bool bConditionColumn = Inventory.Create(Item);

		// Migration 003 : la revision existe et la premiere ecriture optimiste passe.
		FScenoFixture Migrated;
		const bool bRevisionRead = Repo.GetById(Fixtures[0].Id, Migrated);
		const int32 RevisionBefore = Migrated.Revision;
		int32 RevisionAfter = 0;
		const bool bOptimistic = bRevisionRead
			&& Repo.UpdateOptimistic(Migrated, RevisionAfter) == EScenoWriteResult::Ok;

		// Version de base superieure au logiciel : l'ouverture doit etre refusee.
		Database.GetHandle().Execute(
			TEXT("INSERT INTO schema_migrations (version, applied_at) VALUES (99, 0);"));
		Database.Close();

		FScenoDatabase Future;
		FString FutureError;
		const bool bFutureOpened = Future.Open(Path, FutureError);

		UE_LOG(LogScenoData, Display,
			TEXT("[ScenoData] MIGRATION RESULTAT v%d->v%d reussite=%s duree=%.2fms fixtures_avant=%d fixtures_apres=%d ")
			TEXT("colonne_condition=%s revision=%d->%d ecriture_optimiste=%s refus_version_superieure=%s message=\"%s\""),
			VersionBefore, VersionAfter, bMigrated ? TEXT("oui") : TEXT("non"), MigrateMs,
			CountBefore, CountAfter,
			bConditionColumn ? TEXT("ok") : TEXT("echec"),
			RevisionBefore, RevisionAfter, bOptimistic ? TEXT("ok") : TEXT("echec"),
			bFutureOpened ? TEXT("non") : TEXT("oui"), *FutureError);

		ExitWhenDone();
	}

	/** Corruption simulee : integrity_check perd la main et l'ouverture est refusee. */
	void RunCorruptionBench()
	{
		const FString Path = FreshDatabasePath(TEXT("corrupt-source"));

		FScenoDatabase Database;
		FString Error;
		if (!Database.Open(Path, Error))
		{
			UE_LOG(LogScenoData, Error, TEXT("[ScenoData] CORRUPTION echec ouverture : %s"), *Error);
			ExitWhenDone();
			return;
		}

		FScenoProject Project;
		FScenoLayer Layer;
		FString TypeId;
		CreateBaseRecords(Database, Project, Layer, TypeId);

		FScenoFixtureRepo Repo(Database);
		TArray<FScenoFixture> Fixtures = BuildFixtures(Project.Id, Layer.Id, TypeId, 500);
		int32 Inserted = 0;
		Repo.InsertBatch(Fixtures, Inserted);
		Database.Checkpoint(Error);
		Database.Close();

		// Copie puis ecrasement d'une page de donnees.
		const FString CorruptPath = FreshDatabasePath(TEXT("corrupt"));
		IFileManager::Get().Copy(*CorruptPath, *Path, true, true);

		TArray<uint8> Bytes;
		FFileHelper::LoadFileToArray(Bytes, *CorruptPath);
		// En-tete b-tree de la page 1 (schema sqlite_master) : corruption detectee par integrity_check.
		const int32 Offset = 100;
		for (int32 Index = 0; Index < 64 && Offset + Index < Bytes.Num(); ++Index)
		{
			Bytes[Offset + Index] = 0xFF;
		}
		FFileHelper::SaveArrayToFile(Bytes, *CorruptPath);

		FScenoDatabase Corrupted;
		FString CorruptError;
		const double Start = FPlatformTime::Seconds();
		const bool bOpened = Corrupted.Open(CorruptPath, CorruptError);
		const double DetectMs = (FPlatformTime::Seconds() - Start) * 1000.0;

		FString IntegrityError;
		const bool bIntegrity = Corrupted.IsOpen() ? Corrupted.RunIntegrityCheck(IntegrityError) : false;
		Corrupted.Close();

		// Archive .sceno : un octet modifie dans la base embarque doit etre detecte (CRC).
		const FString ArchivePath = GetBenchDirectory() / TEXT("corrupt.sceno");
		FScenoDatabase Source;
		if (Source.Open(Path, Error))
		{
			FScenoProjectFile::Save(ArchivePath, Source, {}, Error);
			Source.Close();
		}

		TArray<uint8> ArchiveBytes;
		FFileHelper::LoadFileToArray(ArchiveBytes, *ArchivePath);
		if (ArchiveBytes.Num() > 512)
		{
			ArchiveBytes[300] ^= 0xFF;
			FFileHelper::SaveArrayToFile(ArchiveBytes, *ArchivePath);
		}

		FString LoadError;
		const bool bArchiveLoaded = FScenoProjectFile::Load(ArchivePath,
			GetBenchDirectory() / TEXT("corrupt-restored.db"), GetBenchDirectory() / TEXT("corrupt-assets"), LoadError);

		UE_LOG(LogScenoData, Display,
			TEXT("[ScenoData] CORRUPTION RESULTAT ouverture_refusee=%s detection=%.1fms integrity_check=%s ")
			TEXT("message=\"%s\" archive_refusee=%s message_archive=\"%s\""),
			bOpened ? TEXT("non") : TEXT("oui"), DetectMs,
			bIntegrity ? TEXT("ok (non detectee)") : *IntegrityError,
			*CorruptError,
			bArchiveLoaded ? TEXT("non") : TEXT("oui"), *LoadError);

		ExitWhenDone();
	}

	void LogDataStatus()
	{
		const FString Path = GetBenchDirectory() / TEXT("bench.db");
		FScenoDatabase Database;
		FString Error;
		if (!Database.Open(Path, Error))
		{
			UE_LOG(LogScenoData, Display, TEXT("[ScenoData] ETAT aucune base de banc (%s)."), *Error);
			return;
		}

		FScenoProjectRepo Projects(Database);
		const TArray<FScenoProject> ProjectList = Projects.List();
		FScenoFixtureRepo Fixtures(Database);

		int32 FixtureTotal = 0;
		for (const FScenoProject& Project : ProjectList)
		{
			FixtureTotal += Fixtures.CountByProject(Project.Id);
		}

		UE_LOG(LogScenoData, Display,
			TEXT("[ScenoData] ETAT base=%s schema=v%d logiciel=v%d journal=%s projets=%d fixtures=%d types=%d taille=%lldo"),
			*Path, Database.GetSchemaVersion(), FScenoDatabase::GetSoftwareSchemaVersion(),
			*Database.GetPragmaValue(TEXT("journal_mode")), ProjectList.Num(), FixtureTotal,
			Fixtures.CountTypes(), IFileManager::Get().FileSize(*Path));
		Database.Close();
	}
}

static FAutoConsoleCommand ScenoDataBenchCommand(
	TEXT("Sceno.DataBench"),
	TEXT("Mesure insertion, ecriture et relecture : Sceno.DataBench <fixtures> (defaut 10000)."),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		RunDataBench(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 10000);
	}));

static FAutoConsoleCommand ScenoDataImportCommand(
	TEXT("Sceno.DataImport"),
	TEXT("Importe une liste de fixtures en une transaction : Sceno.DataImport <fixtures> (defaut 50)."),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		RunImportBench(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 50);
	}));

static FAutoConsoleCommand ScenoDataBackupCommand(
	TEXT("Sceno.DataBackup"),
	TEXT("Sauvegarde un projet en .sceno puis le restaure et verifie l'integrite."),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		RunBackupBench();
	}));

static FAutoConsoleCommand ScenoDataMigrateCommand(
	TEXT("Sceno.DataMigrate"),
	TEXT("Cree une base v1, la migre a la version logiciel et verifie les donnees ; teste le refus d'une version superieure."),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		RunMigrationBench();
	}));

static FAutoConsoleCommand ScenoDataCorruptionCommand(
	TEXT("Sceno.DataCorrupt"),
	TEXT("Corrompt une copie de base et une archive .sceno, verifie detection et refus."),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		RunCorruptionBench();
	}));

static FAutoConsoleCommand ScenoDataStatusCommand(
	TEXT("Sceno.DataStatus"),
	TEXT("Affiche l'etat de la base de banc (version, projets, fixtures, WAL)."),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		LogDataStatus();
	}));
