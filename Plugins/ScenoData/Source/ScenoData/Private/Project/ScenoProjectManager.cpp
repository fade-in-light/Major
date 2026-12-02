// Copyright Epic Games, Inc. All Rights Reserved.

#include "Project/ScenoProjectManager.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "ScenoDataLog.h"
#include "ScenoProjectFile.h"

const TCHAR* FScenoProjectManager::Extension = TEXT("sceno");

FScenoProjectManager::FScenoProjectManager(const FString& RecentIniFilename)
	: Recents(RecentIniFilename)
{
}

FString FScenoProjectManager::GetFileDialogFilter()
{
	return TEXT("Projet ScenoSuite (*.sceno)|*.sceno|Tous les fichiers (*.*)|*.*");
}

FString FScenoProjectManager::MakeWorkingDatabasePath(const FString& ProjectName)
{
	FString SafeName = ProjectName.IsEmpty() ? TEXT("Projet") : ProjectName;
	SafeName.ReplaceInline(TEXT(" "), TEXT("_"));
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Projects");
	return Directory / FString::Printf(TEXT("%s-%s.db"), *SafeName,
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
}

FString FScenoProjectManager::ProjectNameFromPath(const FString& ArchivePath)
{
	FString Name = FPaths::GetBaseFilename(ArchivePath);
	return Name.IsEmpty() ? TEXT("Projet") : Name;
}

bool FScenoProjectManager::RecordFailure(const FString& Message, FString& OutError) const
{
	OutError = Message;
	UE_LOG(LogScenoData, Warning, TEXT("[ScenoProject] echec : %s"), *Message);
	return false;
}

void FScenoProjectManager::MarkDirty(bool bInDirty)
{
	if (Context.IsOpen())
	{
		Context.bDirty = bInDirty;
	}
}

bool FScenoProjectManager::NewProject(const FString& ProjectName, const FString& WorkingDatabasePath,
	FString& OutError)
{
	OutError.Reset();

	if (WorkingDatabasePath.IsEmpty())
	{
		return RecordFailure(TEXT("chemin de base de travail vide"), OutError);
	}
	if (IFileManager::Get().FileExists(*WorkingDatabasePath))
	{
		return RecordFailure(
			FString::Printf(TEXT("la base existe deja, ouverte ou non : %s"), *WorkingDatabasePath), OutError);
	}

	Context.Close();

	if (!Context.Database.Open(WorkingDatabasePath, OutError))
	{
		return RecordFailure(OutError, OutError);
	}

	FScenoProjectRepo Projects(Context.Database);
	Context.Project = FScenoProject();
	Context.Project.Name = ProjectName.IsEmpty() ? TEXT("Nouveau projet") : ProjectName;
	if (!Projects.Create(Context.Project))
	{
		Context.Close();
		return RecordFailure(TEXT("creation du projet impossible"), OutError);
	}

	FScenoLayerRepo Layers(Context.Database);
	FScenoLayer Scene;
	Scene.ProjectId = Context.Project.Id;
	Scene.Name = TEXT("Scene");
	Scene.SortOrder = 0;
	if (!Layers.Create(Scene))
	{
		Context.Close();
		return RecordFailure(TEXT("creation du calque Scene impossible"), OutError);
	}

	Context.WorkingDatabasePath = WorkingDatabasePath;
	Context.ArchivePath.Reset();
	Context.bDirty = true;

	UE_LOG(LogScenoData, Display, TEXT("[ScenoProject] nouveau projet : nom=%s base=%s"),
		*Context.Project.Name, *WorkingDatabasePath);
	return true;
}

bool FScenoProjectManager::OpenProject(const FString& ArchivePath, const FString& WorkingDatabasePath,
	const FString& AssetsDirectory, FString& OutError)
{
	OutError.Reset();

	if (ArchivePath.IsEmpty() || !IFileManager::Get().FileExists(*ArchivePath))
	{
		return RecordFailure(FString::Printf(TEXT("archive introuvable : %s"), *ArchivePath), OutError);
	}

	// Une seule session a la fois sur une archive : le verrou est pris avant lecture.
	if (!Lock.Acquire(ArchivePath, OutError))
	{
		return false;
	}

	Context.Close();

	if (!FScenoProjectFile::Load(ArchivePath, WorkingDatabasePath, AssetsDirectory, OutError))
	{
		Lock.Release();
		return RecordFailure(OutError, OutError);
	}

	if (!Context.Database.Open(WorkingDatabasePath, OutError))
	{
		Lock.Release();
		return RecordFailure(OutError, OutError);
	}

	FScenoProjectRepo Projects(Context.Database);
	TArray<FScenoProject> All = Projects.List();
	if (All.Num() == 0)
	{
		Context.Close();
		Lock.Release();
		return RecordFailure(TEXT("archive sans projet"), OutError);
	}

	Context.Project = All[0];
	Context.ArchivePath = FPaths::ConvertRelativePathToFull(ArchivePath);
	Context.WorkingDatabasePath = WorkingDatabasePath;
	Context.AssetsDirectory = AssetsDirectory;
	Context.bDirty = false;

	Recents.Add(Context.ArchivePath);

	UE_LOG(LogScenoData, Display, TEXT("[ScenoProject] projet ouvert : nom=%s archive=%s"),
		*Context.Project.Name, *Context.ArchivePath);
	return true;
}

bool FScenoProjectManager::SaveProject(FString& OutError)
{
	OutError.Reset();

	if (!Context.IsOpen())
	{
		return RecordFailure(TEXT("aucun projet ouvert"), OutError);
	}
	if (Context.ArchivePath.IsEmpty())
	{
		return RecordFailure(TEXT("projet jamais enregistre : utiliser Enregistrer sous"), OutError);
	}
	return SaveInternal(Context.ArchivePath, OutError);
}

bool FScenoProjectManager::SaveProjectAs(const FString& ArchivePath, FString& OutError)
{
	OutError.Reset();

	if (!Context.IsOpen())
	{
		return RecordFailure(TEXT("aucun projet ouvert"), OutError);
	}
	if (ArchivePath.IsEmpty())
	{
		return RecordFailure(TEXT("chemin d'archive vide"), OutError);
	}

	const FString FullPath = FPaths::ConvertRelativePathToFull(ArchivePath);
	if (!SaveInternal(FullPath, OutError))
	{
		return false;
	}

	Context.ArchivePath = FullPath;
	Recents.Add(FullPath);
	return true;
}

bool FScenoProjectManager::SaveInternal(const FString& ArchivePath, FString& OutError)
{
	// Verrou sur la cible : ecraser l'archive d'une autre session est refuse.
	if (!Lock.IsHeld() || !Lock.GetHeldArchive().Equals(ArchivePath, ESearchCase::IgnoreCase))
	{
		FString LockError;
		if (!Lock.Acquire(ArchivePath, LockError))
		{
			return RecordFailure(LockError, OutError);
		}
	}

	// Le dossier cible doit exister : on ne cree pas d'arborescence implicite.
	const FString Directory = FPaths::GetPath(ArchivePath);
	if (Directory.IsEmpty() || !IFileManager::Get().DirectoryExists(*Directory))
	{
		return RecordFailure(
			FString::Printf(TEXT("dossier d'enregistrement inexistant : %s"), *Directory), OutError);
	}

	// Les assets ne sont pas encore references par le modele : liste vide pour l'instant.
	const TArray<FString> NoAssets;
	if (!FScenoProjectFile::Save(ArchivePath, Context.Database, NoAssets, OutError))
	{
		return RecordFailure(OutError, OutError);
	}

	Context.bDirty = false;
	UE_LOG(LogScenoData, Display, TEXT("[ScenoProject] projet enregistre : archive=%s"), *ArchivePath);
	return true;
}

bool FScenoProjectManager::CloseProject(FString& OutError)
{
	OutError.Reset();

	if (!Context.IsOpen())
	{
		return true;
	}

	const FString Title = Context.GetDisplayName();
	Lock.Release();
	Context.Close();
	UE_LOG(LogScenoData, Display, TEXT("[ScenoProject] projet ferme : nom=%s"), *Title);
	return true;
}

const FScenoRecentProjects& FScenoProjectManager::GetRecents()
{
	if (!bRecentsLoaded)
	{
		Recents.Load();
		Recents.PruneMissing();
		bRecentsLoaded = true;
	}
	return Recents;
}

bool FScenoProjectManager::OpenRecent(int32 Index, const FString& WorkingDatabasePath,
	const FString& AssetsDirectory, FString& OutError)
{
	const FScenoRecentProjects& Loaded = GetRecents();
	if (!Loaded.Get().IsValidIndex(Index))
	{
		return RecordFailure(FString::Printf(TEXT("recent hors liste : %d"), Index), OutError);
	}

	const FString Archive = Loaded.Get()[Index];
	if (!IFileManager::Get().FileExists(*Archive))
	{
		// Chemin disparu depuis la derniere lecture : on le retire et on le dit.
		Recents.Remove(Archive);
		bRecentsLoaded = true;
		return RecordFailure(FString::Printf(TEXT("recent introuvable, retire de la liste : %s"), *Archive),
			OutError);
	}

	return OpenProject(Archive, WorkingDatabasePath, AssetsDirectory, OutError);
}
