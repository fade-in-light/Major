// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoRoomPersistence.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoStateRepo.h"
#include "Scene/ScenoRoom.h"

namespace
{
	const TCHAR* ActiveRoomId = TEXT("room:active");
	const TCHAR* RoomKind = TEXT("room");
	const TCHAR* RoomMeta = TEXT("{\"version\":1}");
}

bool ScenoRoomPersistence::SaveActive(FScenoDatabase& Database, const FString& ProjectId,
	const FScenoRoom& Room, FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return false;
	}

	FString Json;
	if (!ScenoRoomJson::ToJson(Room, Json))
	{
		OutError = TEXT("serialisation de la salle impossible");
		return false;
	}

	const FTCHARToUTF8 Utf8(*Json);
	TArray<uint8> Payload;
	Payload.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	FScenoStateRepo Repo(Database);
	if (!Repo.Save(ActiveRoomId, ProjectId, RoomKind, RoomMeta, Payload))
	{
		OutError = TEXT("ecriture de la salle impossible");
		return false;
	}
	return true;
}

bool ScenoRoomPersistence::LoadActive(FScenoDatabase& Database, const FString& ProjectId,
	FScenoRoom& OutRoom, FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return false;
	}

	FScenoStateRepo Repo(Database);
	FScenoStateRecord Record;
	if (!Repo.Load(ActiveRoomId, Record))
	{
		OutError = TEXT("aucune salle enregistree");
		return false;
	}
	if (Record.ProjectId != ProjectId || Record.Kind != RoomKind)
	{
		OutError = TEXT("salle enregistree pour un autre projet");
		return false;
	}
	if (Record.Data.Num() == 0)
	{
		OutError = TEXT("salle enregistree vide");
		return false;
	}

	const ANSICHAR* Data = reinterpret_cast<const ANSICHAR*>(Record.Data.GetData());
	const FUTF8ToTCHAR Converted(Data, Record.Data.Num());
	const FString Json(Converted.Length(), Converted.Get());
	return ScenoRoomJson::FromJson(Json, OutRoom, OutError);
}

bool ScenoRoomPersistence::DeleteActive(FScenoDatabase& Database, const FString& ProjectId,
	FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return false;
	}
	FScenoStateRepo Repo(Database);
	FScenoStateRecord Record;
	if (!Repo.Load(ActiveRoomId, Record) || Record.ProjectId != ProjectId)
	{
		OutError = TEXT("aucune salle active a effacer");
		return false;
	}
	if (!Repo.Delete(ActiveRoomId))
	{
		OutError = TEXT("suppression de la salle impossible");
		return false;
	}
	return true;
}
