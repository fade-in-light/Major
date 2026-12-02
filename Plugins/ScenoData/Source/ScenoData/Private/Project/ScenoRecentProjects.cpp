// Copyright Epic Games, Inc. All Rights Reserved.

#include "Project/ScenoRecentProjects.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/** Chemin absolu et uniformise (les separateurs Windows varient selon la source). */
	FString NormalizeProjectPath(const FString& InPath)
	{
		FString Path = InPath.TrimStartAndEnd();
		if (Path.IsEmpty())
		{
			return Path;
		}
		FPaths::NormalizeFilename(Path);
		return FPaths::ConvertRelativePathToFull(Path);
	}
}

FScenoRecentProjects::FScenoRecentProjects(const FString& InIniFilename)
	: IniFilename(InIniFilename.IsEmpty() ? DefaultIniFilename() : InIniFilename)
{
}

int32 FScenoRecentProjects::MaxEntries()
{
	return 8;
}

FString FScenoRecentProjects::DefaultIniFilename()
{
	return FPaths::ProjectSavedDir() / TEXT("Config/ScenoAppProjects.txt");
}

void FScenoRecentProjects::Load()
{
	Entries.Reset();

	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *IniFilename))
	{
		// Fichier absent : liste vide, ce n'est pas une erreur.
		return;
	}

	for (const FString& Line : Lines)
	{
		const FString Path = NormalizeProjectPath(Line);
		if (Path.IsEmpty())
		{
			continue;
		}
		const bool bAlreadyListed = Entries.ContainsByPredicate([&Path](const FString& Existing)
		{
			return Existing.Equals(Path, ESearchCase::IgnoreCase);
		});
		if (!bAlreadyListed)
		{
			Entries.Add(Path);
		}
		if (Entries.Num() >= MaxEntries())
		{
			break;
		}
	}
}

void FScenoRecentProjects::Save() const
{
	const FString Directory = FPaths::GetPath(IniFilename);
	if (!Directory.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*Directory, true);
	}

	const FString Content = FString::Join(Entries, LINE_TERMINATOR);
	FFileHelper::SaveStringToFile(Content, *IniFilename);
}

bool FScenoRecentProjects::Add(const FString& ProjectPath)
{
	const FString Path = NormalizeProjectPath(ProjectPath);
	if (Path.IsEmpty())
	{
		return false;
	}

	// Deduplication insensible a la casse : Windows ne distingue pas C:\a de c:\a.
	Entries.RemoveAll([&Path](const FString& Existing)
	{
		return Existing.Equals(Path, ESearchCase::IgnoreCase);
	});

	Entries.Insert(Path, 0);
	if (Entries.Num() > MaxEntries())
	{
		Entries.SetNum(MaxEntries());
	}

	Save();
	return true;
}

bool FScenoRecentProjects::Remove(const FString& ProjectPath)
{
	const FString Path = NormalizeProjectPath(ProjectPath);
	const int32 Removed = Entries.RemoveAll([&Path](const FString& Existing)
	{
		return Existing.Equals(Path, ESearchCase::IgnoreCase);
	});
	if (Removed > 0)
	{
		Save();
	}
	return Removed > 0;
}

int32 FScenoRecentProjects::PruneMissing()
{
	const int32 Before = Entries.Num();
	Entries.RemoveAll([](const FString& Path)
	{
		return !IFileManager::Get().FileExists(*Path);
	});
	const int32 Removed = Before - Entries.Num();
	if (Removed > 0)
	{
		Save();
	}
	return Removed;
}
