// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/ScenoPhotoPersistence.h"

#include "JsonObjectConverter.h"
#include "Repo/ScenoStateRepo.h"

namespace
{
	const TCHAR* ProfileKind = TEXT("photo.profile");
	const TCHAR* ResultKind = TEXT("photo.result");

	TArray<uint8> ToBytes(const FString& Text)
	{
		FTCHARToUTF8 Utf8(*Text);
		return TArray<uint8>(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	}

	FString FromBytes(const TArray<uint8>& Bytes)
	{
		if (Bytes.Num() == 0)
		{
			return FString();
		}
		return FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num()));
	}
}

bool ScenoPhotoPersistence::SaveProfile(FScenoDatabase& Database, const FString& ProjectId,
	const FString& SourceId, const FString& FileName, const TArray<uint8>& SourceBytes,
	const FScenoPhotometricProfile& Profile, FString& OutError)
{
	if (ProjectId.IsEmpty() || SourceId.IsEmpty())
	{
		OutError = TEXT("projet ou source vide");
		return false;
	}

	FScenoPhotoProfileRecord Record;
	Record.Profile = Profile;
	Record.FileName = FileName;
	Record.bHasSourceFile = SourceBytes.Num() > 0;

	FString Meta;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Record, Meta))
	{
		OutError = TEXT("serialisation du profil impossible");
		return false;
	}

	FScenoStateRepo Repo(Database);
	if (!Repo.Save(FString::Printf(TEXT("photo.profile:%s"), *SourceId), ProjectId,
		ProfileKind, Meta, SourceBytes))
	{
		OutError = TEXT("ecriture du profil impossible");
		return false;
	}
	return true;
}

bool ScenoPhotoPersistence::LoadProfile(FScenoDatabase& Database, const FString& SourceId,
	FScenoPhotometricProfile& OutProfile, FString& OutFileName, TArray<uint8>& OutSourceBytes,
	FString& OutError)
{
	FScenoStateRepo Repo(Database);
	FScenoStateRecord Record;
	if (!Repo.Load(FString::Printf(TEXT("photo.profile:%s"), *SourceId), Record))
	{
		OutError = TEXT("profil introuvable");
		return false;
	}

	FScenoPhotoProfileRecord Stored;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(Record.MetaJson, &Stored, 0, 0))
	{
		OutError = TEXT("metadonnees de profil invalides");
		return false;
	}

	OutProfile = Stored.Profile;
	OutFileName = Stored.FileName;
	OutSourceBytes = Record.Data;

	if (OutProfile.VerticalAnglesDeg.Num() == 0)
	{
		// Ancien format : le blob etait le profil JSON lui-meme.
		if (!FJsonObjectConverter::JsonObjectStringToUStruct(
			FromBytes(Record.Data), &OutProfile, 0, 0))
		{
			OutError = TEXT("profil JSON invalide");
			return false;
		}
	}
	return true;
}

bool ScenoPhotoPersistence::SaveResult(FScenoDatabase& Database, const FString& ProjectId,
	const FString& SourceId, const FScenoLuxGrid& Grid, const FScenoPhotometryPanel& Panel,
	const FString& Csv, FString& OutError)
{
	if (ProjectId.IsEmpty() || SourceId.IsEmpty())
	{
		OutError = TEXT("projet ou source vide");
		return false;
	}

	FScenoPhotoResultRecord Record;
	Record.Grid = Grid;
	Record.Panel = Panel;
	Record.Csv = Csv;
	Record.SourceId = SourceId;

	FString Json;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Record, Json))
	{
		OutError = TEXT("serialisation du resultat impossible");
		return false;
	}

	FScenoStateRepo Repo(Database);
	if (!Repo.Save(FString::Printf(TEXT("photo.result:%s"), *SourceId), ProjectId,
		ResultKind, TEXT("{\"version\":1}"), ToBytes(Json)))
	{
		OutError = TEXT("ecriture du resultat impossible");
		return false;
	}
	return true;
}

bool ScenoPhotoPersistence::LoadResult(FScenoDatabase& Database, const FString& SourceId,
	FScenoLuxGrid& OutGrid, FScenoPhotometryPanel& OutPanel, FString& OutCsv, FString& OutError)
{
	FScenoStateRepo Repo(Database);
	FScenoStateRecord Record;
	if (!Repo.Load(FString::Printf(TEXT("photo.result:%s"), *SourceId), Record))
	{
		OutError = TEXT("resultat introuvable");
		return false;
	}

	FScenoPhotoResultRecord Stored;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(FromBytes(Record.Data), &Stored, 0, 0))
	{
		OutError = TEXT("resultat JSON invalide");
		return false;
	}

	OutGrid = Stored.Grid;
	OutPanel = Stored.Panel;
	OutCsv = Stored.Csv;
	return true;
}
