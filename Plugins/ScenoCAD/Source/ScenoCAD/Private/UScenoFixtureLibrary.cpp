// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoFixtureLibrary.h"

void UScenoFixtureLibrary::Register(const FScenoFixtureType& Type)
{
	Types.Add(Type);
}

bool UScenoFixtureLibrary::Find(FGuid Id, FScenoFixtureType& OutType) const
{
	for (const FScenoFixtureType& T : Types)
	{
		if (T.Id == Id)
		{
			OutType = T;
			return true;
		}
	}
	return false;
}
