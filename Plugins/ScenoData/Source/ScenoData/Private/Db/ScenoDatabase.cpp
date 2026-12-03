// Copyright Epic Games, Inc. All Rights Reserved.

#include "Db/ScenoDatabase.h"

#include "Db/ScenoTransaction.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScenoDataLog.h"

namespace
{
	/** Migrations embarquees, dans l'ordre : l'indice + 1 est le numero de version. */
	const TCHAR* MigrationFiles[] =
	{
		TEXT("001_init.sql"),
		TEXT("002_add_inventory_condition.sql"),
		TEXT("003_add_revision.sql"),
		TEXT("004_add_state.sql"),
		TEXT("005_units_meters.sql"),
		TEXT("006_add_layer_color_lock.sql"),
		TEXT("007_add_groups.sql"),
		TEXT("008_add_accessories.sql"),
		TEXT("009_add_cabling.sql"),
		TEXT("010_add_viewport_camera.sql"),
		TEXT("011_add_fixture_type_metadata.sql"),
		TEXT("012_add_collaboration.sql"),
		TEXT("013_add_cable_label.sql"),
		TEXT("014_add_checklists.sql"),
	};
	constexpr int32 MigrationCount = UE_ARRAY_COUNT(MigrationFiles);

	FString GetMigrationsDirectory()
	{
		if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ScenoData")))
		{
			return FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir() / TEXT("Source/ScenoData/Private/Db/Migrations"));
		}
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectPluginsDir() / TEXT("ScenoData/Source/ScenoData/Private/Db/Migrations"));
	}

	/**
	 * Decoupe un fichier de migration en instructions.
	 *
	 * Les commentaires `--` sont retires et le decoupage se fait sur `;` hors chaine : les
	 * migrations ne contiennent donc pas de point-virgule dans une chaine litterale.
	 */
	void SplitSqlStatements(const FString& Sql, TArray<FString>& OutStatements)
	{
		FString Current;
		bool bInString = false;
		const int32 Length = Sql.Len();

		for (int32 Index = 0; Index < Length; ++Index)
		{
			const TCHAR Char = Sql[Index];
			if (!bInString && Char == TEXT('-') && Index + 1 < Length && Sql[Index + 1] == TEXT('-'))
			{
				while (Index < Length && Sql[Index] != TEXT('\n'))
				{
					++Index;
				}
				Current.AppendChar(TEXT('\n'));
				continue;
			}

			if (Char == TEXT('\''))
			{
				bInString = !bInString;
			}

			if (Char == TEXT(';') && !bInString)
			{
				const FString Trimmed = Current.TrimStartAndEnd();
				if (!Trimmed.IsEmpty())
				{
					OutStatements.Add(Trimmed);
				}
				Current.Reset();
				continue;
			}

			Current.AppendChar(Char);
		}

		const FString Tail = Current.TrimStartAndEnd();
		if (!Tail.IsEmpty())
		{
			OutStatements.Add(Tail);
		}
	}
}

FScenoDatabase::FScenoDatabase() = default;

FScenoDatabase::~FScenoDatabase()
{
	Close();
}

bool FScenoDatabase::Open(const FString& InFilename, FString& OutError)
{
	return OpenAtVersion(InFilename, GetSoftwareSchemaVersion(), OutError);
}

bool FScenoDatabase::OpenAtVersion(const FString& InFilename, int32 MigrateToVersion, FString& OutError)
{
	return OpenInternal(InFilename, MigrateToVersion, OutError);
}

bool FScenoDatabase::OpenInternal(const FString& InFilename, int32 MigrateToVersion, FString& OutError)
{
	Close();
	OutError.Reset();

	if (InFilename.IsEmpty())
	{
		OutError = TEXT("chemin de base vide");
		return false;
	}

	const FString FullPath = FPaths::ConvertRelativePathToFull(InFilename);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FullPath), true);

	if (!Database.Open(*FullPath, ESQLiteDatabaseOpenMode::ReadWriteCreate))
	{
		OutError = FString::Printf(TEXT("ouverture impossible de %s : %s"), *FullPath, *Database.GetLastError());
		return false;
	}
	Filename = FullPath;

	// Integrite avant tout reglage et toute ecriture : une base abimee est refusee, pas migree.
	if (!Database.PerformQuickIntegrityCheck())
	{
		OutError = FString::Printf(TEXT("verification d'integrite echouee (%s) : %s"),
			*FullPath, *Database.GetLastError());
		Close();
		return false;
	}

	if (!ApplyPragmas(OutError))
	{
		Close();
		return false;
	}

	if (!EnsureMigrationTable(OutError))
	{
		Close();
		return false;
	}

	const int32 BaseVersion = GetSchemaVersion();
	const int32 SoftwareVersion = GetSoftwareSchemaVersion();
	if (BaseVersion > SoftwareVersion)
	{
		OutError = FString::Printf(
			TEXT("base en version %d, logiciel en version %d : mettre le logiciel a jour avant d'ouvrir ce projet"),
			BaseVersion, SoftwareVersion);
		Close();
		return false;
	}

	if (!MigrateTo(MigrateToVersion, OutError))
	{
		Close();
		return false;
	}

	return true;
}

void FScenoDatabase::Close()
{
	if (Database.IsValid())
	{
		Database.Close();
	}
	Filename.Reset();
}

bool FScenoDatabase::ApplyPragmas(FString& OutError)
{
	// WAL : lectures concurrentes pendant une ecriture ; un seul ecrivain.
	if (!Database.Execute(TEXT("PRAGMA journal_mode=WAL;")))
	{
		OutError = FString::Printf(TEXT("journal_mode=WAL refuse : %s"), *Database.GetLastError());
		return false;
	}

	// Un build SQLiteCore sans couche OS native (bCompileCustomSQLitePlatform=True) n'a pas de
	// memoire partagee : SQLite refuse WAL et reste en journal par defaut. On le signale et on
	// retombe sur TRUNCATE, qui garde les transactions atomiques.
	const FString JournalMode = GetPragmaValue(TEXT("journal_mode"));
	bool bWal = JournalMode.Equals(TEXT("wal"), ESearchCase::IgnoreCase);
	if (!bWal)
	{
		UE_LOG(LogScenoData, Warning,
			TEXT("[ScenoData] WAL indisponible (journal_mode=%s) : bCompileCustomSQLitePlatform doit etre False. Repli sur TRUNCATE."),
			*JournalMode);
		Database.Execute(TEXT("PRAGMA journal_mode=TRUNCATE;"));
	}

	if (!Database.Execute(bWal ? TEXT("PRAGMA synchronous=NORMAL;") : TEXT("PRAGMA synchronous=FULL;"))
		|| !Database.Execute(TEXT("PRAGMA foreign_keys=ON;"))
		|| !Database.Execute(TEXT("PRAGMA busy_timeout=5000;")))
	{
		OutError = FString::Printf(TEXT("pragmas refuses : %s"), *Database.GetLastError());
		return false;
	}

	return true;
}

bool FScenoDatabase::EnsureMigrationTable(FString& OutError)
{
	if (!Database.Execute(TEXT("CREATE TABLE IF NOT EXISTS schema_migrations (version INTEGER PRIMARY KEY, applied_at INTEGER NOT NULL);")))
	{
		OutError = FString::Printf(TEXT("table schema_migrations impossible : %s"), *Database.GetLastError());
		return false;
	}
	return true;
}

int32 FScenoDatabase::GetSoftwareSchemaVersion()
{
	return MigrationCount;
}

int32 FScenoDatabase::GetSchemaVersion()
{
	if (!Database.IsValid())
	{
		return 0;
	}

	int32 Version = 0;
	Database.Execute(TEXT("SELECT COALESCE(MAX(version), 0) FROM schema_migrations;"),
		[&Version](const FSQLitePreparedStatement& Statement)
		{
			Statement.GetColumnValueByIndex(0, Version);
			return ESQLitePreparedStatementExecuteRowResult::Continue;
		});
	return Version;
}

bool FScenoDatabase::MigrateTo(int32 TargetVersion, FString& OutError)
{
	if (!IsOpen())
	{
		OutError = TEXT("base fermee");
		return false;
	}

	const int32 SoftwareVersion = GetSoftwareSchemaVersion();
	const int32 CurrentVersion = GetSchemaVersion();
	if (CurrentVersion > SoftwareVersion)
	{
		OutError = FString::Printf(TEXT("base en version %d > logiciel %d"), CurrentVersion, SoftwareVersion);
		return false;
	}

	TargetVersion = FMath::Clamp(TargetVersion, 0, SoftwareVersion);
	if (TargetVersion <= CurrentVersion)
	{
		return true;
	}

	// Sauvegarde du fichier avant la premiere migration.
	if (CurrentVersion > 0 && !BackupBeforeMigration(CurrentVersion, OutError))
	{
		return false;
	}

	const FString Directory = GetMigrationsDirectory();
	for (int32 Version = CurrentVersion + 1; Version <= TargetVersion; ++Version)
	{
		const TCHAR* MigrationFile = MigrationFiles[Version - 1];
		const FString SqlFile = Directory / MigrationFile;

		FString Sql;
		if (!FFileHelper::LoadFileToString(Sql, *SqlFile))
		{
			OutError = FString::Printf(TEXT("migration %d introuvable : %s"), Version, *SqlFile);
			return false;
		}

		TArray<FString> Statements;
		SplitSqlStatements(Sql, Statements);
		if (Statements.Num() == 0)
		{
			OutError = FString::Printf(TEXT("migration %d vide : %s"), Version, *SqlFile);
			return false;
		}

		// Une migration est atomique : tout le fichier ou rien.
		FScenoTransaction Transaction(*this);
		if (!Transaction.IsActive())
		{
			OutError = Transaction.GetError();
			return false;
		}

		bool bApplied = true;
		for (const FString& Statement : Statements)
		{
			if (!Database.Execute(*Statement))
			{
				OutError = FString::Printf(TEXT("migration %d (%s) : %s"),
					Version, MigrationFile, *Database.GetLastError());
				bApplied = false;
				break;
			}
		}

		if (bApplied)
		{
			FSQLitePreparedStatement Record = Database.PrepareStatement(
				TEXT("INSERT INTO schema_migrations (version, applied_at) VALUES (:version, :applied_at);"));
			Record.SetBindingValueByName(TEXT(":version"), Version);
			Record.SetBindingValueByName(TEXT(":applied_at"), FDateTime::UtcNow().ToUnixTimestamp());

			bApplied = Record.Execute();
			if (!bApplied)
			{
				OutError = FString::Printf(TEXT("enregistrement de la migration %d impossible : %s"),
					Version, *Database.GetLastError());
			}
		}

		if (!bApplied)
		{
			Transaction.Rollback();
			return false;
		}

		if (!Transaction.Commit())
		{
			OutError = Transaction.GetError();
			return false;
		}

		UE_LOG(LogScenoData, Log, TEXT("[ScenoData] Migration %d appliquee (%s)."), Version, MigrationFile);
	}

	Database.SetUserVersion(GetSchemaVersion());
	return true;
}

bool FScenoDatabase::BackupBeforeMigration(int32 FromVersion, FString& OutError)
{
	const FString BackupPath = FString::Printf(TEXT("%s.bak-v%d"), *Filename, FromVersion);
	if (!CreateSnapshot(BackupPath, OutError))
	{
		return false;
	}

	UE_LOG(LogScenoData, Log, TEXT("[ScenoData] Sauvegarde avant migration : %s"), *BackupPath);
	return true;
}

bool FScenoDatabase::CreateSnapshot(const FString& TargetPath, FString& OutError)
{
	if (!IsOpen())
	{
		OutError = TEXT("base fermee");
		return false;
	}

	if (TargetPath.IsEmpty())
	{
		OutError = TEXT("chemin de copie vide");
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(TargetPath), true);
	IFileManager::Get().Delete(*TargetPath, false, true, true);

	FString EscapedPath = TargetPath;
	EscapedPath.ReplaceInline(TEXT("'"), TEXT("''"));

	const FString Sql = FString::Printf(TEXT("VACUUM INTO '%s'; "), *EscapedPath);
	if (!Database.Execute(*Sql))
	{
		OutError = FString::Printf(TEXT("copie de la base impossible (%s) : %s"),
			*TargetPath, *Database.GetLastError());
		return false;
	}

	return true;
}

bool FScenoDatabase::RunIntegrityCheck(FString& OutError)
{
	if (!IsOpen())
	{
		OutError = TEXT("base fermee");
		return false;
	}

	FString Result;
	const int64 Rows = Database.Execute(TEXT("PRAGMA integrity_check;"),
		[&Result](const FSQLitePreparedStatement& Statement)
		{
			Statement.GetColumnValueByIndex(0, Result);
			return ESQLitePreparedStatementExecuteRowResult::Stop;
		});

	if (Rows <= 0)
	{
		OutError = FString::Printf(TEXT("integrity_check impossible : %s"), *Database.GetLastError());
		return false;
	}

	if (!Result.Equals(TEXT("ok"), ESearchCase::IgnoreCase))
	{
		OutError = FString::Printf(TEXT("integrity_check : %s"), *Result);
		return false;
	}

	return true;
}

bool FScenoDatabase::Checkpoint(FString& OutError)
{
	if (!IsOpen())
	{
		OutError = TEXT("base fermee");
		return false;
	}

	// Hors WAL (repli TRUNCATE), le fichier principal est deja complet : rien a vider.
	if (!GetPragmaValue(TEXT("journal_mode")).Equals(TEXT("wal"), ESearchCase::IgnoreCase))
	{
		return true;
	}

	if (!Database.Execute(TEXT("PRAGMA wal_checkpoint(TRUNCATE);")))
	{
		OutError = FString::Printf(TEXT("wal_checkpoint echoue : %s"), *Database.GetLastError());
		return false;
	}
	return true;
}

FString FScenoDatabase::GetPragmaValue(const TCHAR* PragmaName)
{
	FString Value;
	if (!IsOpen() || PragmaName == nullptr)
	{
		return Value;
	}

	const FString Statement = FString::Printf(TEXT("PRAGMA %s;"), PragmaName);
	Database.Execute(*Statement,
		[&Value](const FSQLitePreparedStatement& InStatement)
		{
			ESQLiteColumnType ColumnType = ESQLiteColumnType::Null;
			InStatement.GetColumnTypeByIndex(0, ColumnType);
			if (ColumnType == ESQLiteColumnType::Float)
			{
				double Number = 0.0;
				InStatement.GetColumnValueByIndex(0, Number);
				Value = FString::SanitizeFloat(Number);
			}
			else if (ColumnType == ESQLiteColumnType::Integer)
			{
				int64 Number = 0;
				InStatement.GetColumnValueByIndex(0, Number);
				Value = FString::Printf(TEXT("%lld"), Number);
			}
			else if (ColumnType == ESQLiteColumnType::String)
			{
				InStatement.GetColumnValueByIndex(0, Value);
			}
			return ESQLitePreparedStatementExecuteRowResult::Stop;
		});

	return Value;
}
