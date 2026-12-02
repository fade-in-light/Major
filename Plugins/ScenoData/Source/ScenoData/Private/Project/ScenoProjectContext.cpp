// Copyright Epic Games, Inc. All Rights Reserved.

#include "Project/ScenoProjectContext.h"

void FScenoProjectContext::Close()
{
	if (Database.IsOpen())
	{
		Database.Close();
	}
	Project = FScenoProject();
	ArchivePath.Reset();
	WorkingDatabasePath.Reset();
	AssetsDirectory.Reset();
	bDirty = false;
}

FString FScenoProjectContext::GetDisplayName() const
{
	return Project.Name.IsEmpty()
		? NSLOCTEXT("ScenoProject", "UntitledProject", "Sans titre").ToString()
		: Project.Name;
}

FString FScenoProjectContext::GetWindowTitle() const
{
	if (!IsOpen())
	{
		return TEXT("ScenoSuite");
	}
	return FString::Printf(TEXT("ScenoSuite — %s%s"), *GetDisplayName(), bDirty ? TEXT(" *") : TEXT(""));
}
