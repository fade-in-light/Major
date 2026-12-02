// Copyright Epic Games, Inc. All Rights Reserved.

#include "Db/ScenoTransaction.h"

#include "Db/ScenoDatabase.h"
#include "ScenoDataLog.h"

FScenoTransaction::FScenoTransaction(FScenoDatabase& InDatabase)
	: Database(&InDatabase)
{
	if (!Database->IsOpen())
	{
		Error = TEXT("transaction sur une base fermee");
		return;
	}

	bActive = Database->GetHandle().Execute(TEXT("BEGIN IMMEDIATE;"));
	if (!bActive)
	{
		Error = FString::Printf(TEXT("BEGIN IMMEDIATE refuse : %s"), *Database->GetLastError());
	}
}

FScenoTransaction::~FScenoTransaction()
{
	if (bActive)
	{
		UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] Transaction non validee : rollback."));
		Rollback();
	}
}

bool FScenoTransaction::Commit()
{
	if (!bActive || Database == nullptr)
	{
		return false;
	}

	bActive = false;
	if (!Database->GetHandle().Execute(TEXT("COMMIT;")))
	{
		Error = FString::Printf(TEXT("COMMIT refuse : %s"), *Database->GetLastError());
		return false;
	}
	return true;
}

void FScenoTransaction::Rollback()
{
	if (!bActive || Database == nullptr)
	{
		return;
	}

	bActive = false;
	if (!Database->GetHandle().Execute(TEXT("ROLLBACK;")))
	{
		Error = FString::Printf(TEXT("ROLLBACK refuse : %s"), *Database->GetLastError());
	}
}
