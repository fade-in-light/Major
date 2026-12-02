// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Project/ScenoProjectContext.h"
#include "Project/ScenoProjectLock.h"
#include "Project/ScenoRecentProjects.h"

/**
 * Cycle de vie des projets `.sceno` (E05).
 *
 * New / Open / Save / SaveAs / Close, plus la liste des recents. Aucune dependance
 * Slate ni editeur : tout est utilisable en headless et testable sans fenetre. Les
 * dialogues de fichiers et le titre de fenetre sont branches par l'appelant.
 *
 * Un projet neuf n'a pas d'archive : `SaveProject` echoue explicitement et c'est
 * `SaveProjectAs` qui fixe le chemin. `SaveProject` reussit uniquement apres un
 * enregistrement initial.
 */
class SCENODATA_API FScenoProjectManager
{
public:
	/** Extension des archives, sans point. */
	static const TCHAR* Extension;

	/** Filtre de dialogue de fichier, pour l'appelant. */
	static FString GetFileDialogFilter();

	/** Base de travail temporaire, unique, nommee d'apres le projet. */
	static FString MakeWorkingDatabasePath(const FString& ProjectName);

	/** Nom du projet deduit du nom de fichier de l'archive. */
	static FString ProjectNameFromPath(const FString& ArchivePath);

	/** `RecentIniFilename` vide : recents dans `Saved/Config/ScenoAppProjects.ini`. */
	explicit FScenoProjectManager(const FString& RecentIniFilename = FString());

	/** Cree base + projet + calque "Scene". Echoue si la base existe deja. */
	bool NewProject(const FString& ProjectName, const FString& WorkingDatabasePath, FString& OutError);

	/** Extrait l'archive dans la base de travail et ouvre le projet qu'elle contient. */
	bool OpenProject(const FString& ArchivePath, const FString& WorkingDatabasePath,
		const FString& AssetsDirectory, FString& OutError);

	/** Enregistre dans l'archive courante. Echoue si le projet n'a jamais ete enregistre. */
	bool SaveProject(FString& OutError);

	/** Enregistre sous un nouveau chemin et l'ajoute aux recents. */
	bool SaveProjectAs(const FString& ArchivePath, FString& OutError);

	/** Ferme la base et oublie le projet ; les recents sont conserves. */
	bool CloseProject(FString& OutError);

	bool IsOpen() const { return Context.IsOpen(); }
	bool HasArchive() const { return !Context.ArchivePath.IsEmpty(); }
	bool IsDirty() const { return Context.bDirty; }
	void MarkDirty(bool bInDirty = true);

	FString GetWindowTitle() const { return Context.GetWindowTitle(); }
	const FScenoProjectContext& GetContext() const { return Context; }

	/** Base de travail ouverte : les vues y branchent leurs repositories. */
	FScenoDatabase& GetDatabase() { return Context.Database; }
	const FScenoProject& GetProject() const { return Context.Project; }

	/** Recents : lecture paresseuse au premier appel, chemins disparus retires. */
	const FScenoRecentProjects& GetRecents();

	/** Ouvre le recent `Index` ; verifie qu'il existe encore. */
	bool OpenRecent(int32 Index, const FString& WorkingDatabasePath,
		const FString& AssetsDirectory, FString& OutError);

private:
	bool RecordFailure(const FString& Message, FString& OutError) const;
	bool SaveInternal(const FString& ArchivePath, FString& OutError);

	FScenoProjectContext Context;
	FScenoRecentProjects Recents;
	/** Verrou de l'archive courante : deux sessions ne peuvent pas ecraser le meme .sceno. */
	FScenoProjectLock Lock;
	bool bRecentsLoaded = false;
};
