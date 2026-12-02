// Copyright Epic Games, Inc. All Rights Reserved.

#include "Calc/ScenoRiggingPersistence.h"

#include "JsonObjectConverter.h"
#include "Repo/ScenoStateRepo.h"

namespace
{
	const TCHAR* RiggingKind = TEXT("rigging.structure");
}

bool ScenoRiggingPersistence::SaveStructure(FScenoDatabase& Database, const FString& ProjectId,
	const FString& StructureId, const FScenoStructure& Structure, FString& OutError)
{
	if (ProjectId.IsEmpty())
	{
		OutError = TEXT("projet vide");
		return false;
	}
	if (StructureId.IsEmpty())
	{
		OutError = TEXT("identifiant de structure vide");
		return false;
	}

	FString Json;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Structure, Json))
	{
		OutError = TEXT("serialisation JSON de la structure impossible");
		return false;
	}

	FTCHARToUTF8 Utf8(*Json);
	TArray<uint8> Bytes(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	FScenoStateRepo Repo(Database);
	if (!Repo.Save(FString::Printf(TEXT("rigging:%s"), *StructureId), ProjectId, RiggingKind,
		TEXT("{\"version\":1}"), Bytes))
	{
		OutError = TEXT("ecriture de la structure impossible");
		return false;
	}
	return true;
}

bool ScenoRiggingPersistence::LoadStructure(FScenoDatabase& Database, const FString& StructureId,
	FScenoStructure& OutStructure, FString& OutError)
{
	FScenoStateRepo Repo(Database);
	FScenoStateRecord Record;
	if (!Repo.Load(FString::Printf(TEXT("rigging:%s"), *StructureId), Record))
	{
		OutError = TEXT("structure introuvable");
		return false;
	}
	if (Record.Data.Num() == 0)
	{
		OutError = TEXT("structure vide");
		return false;
	}

	const FString Json = FString(FUTF8ToTCHAR(
		reinterpret_cast<const ANSICHAR*>(Record.Data.GetData()), Record.Data.Num()));
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &OutStructure, 0, 0))
	{
		OutError = TEXT("JSON de structure invalide");
		return false;
	}
	return true;
}

int32 ScenoRiggingPersistence::ListStructures(FScenoDatabase& Database, const FString& ProjectId,
	TArray<FString>& OutStructureIds)
{
	FScenoStateRepo Repo(Database);
	TArray<FScenoStateRecord> Records;
	Repo.ListByKind(ProjectId, RiggingKind, Records);
	OutStructureIds.Reset();
	for (const FScenoStateRecord& Record : Records)
	{
		FString Id = Record.Id;
		Id.RemoveFromStart(TEXT("rigging:"));
		OutStructureIds.Add(Id);
	}
	return OutStructureIds.Num();
}
