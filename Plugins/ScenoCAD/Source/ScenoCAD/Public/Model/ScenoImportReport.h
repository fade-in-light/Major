// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoImportReport.generated.h"

USTRUCT(BlueprintType)
struct FScenoImportError
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString File;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Line = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Node;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Message;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsError = true;
};

USTRUCT(BlueprintType)
struct FScenoImportReport
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FScenoImportError> Entries;

	bool HasErrors() const
	{
		for (const FScenoImportError& E : Entries)
		{
			if (E.bIsError) return true;
		}
		return false;
	}

	void AddError(const FString& File, int32 Line, const FString& Node, const FString& Message)
	{
		FScenoImportError E;
		E.File = File; E.Line = Line; E.Node = Node; E.Message = Message; E.bIsError = true;
		Entries.Add(E);
	}

	void AddWarning(const FString& File, int32 Line, const FString& Node, const FString& Message)
	{
		FScenoImportError E;
		E.File = File; E.Line = Line; E.Node = Node; E.Message = Message; E.bIsError = false;
		Entries.Add(E);
	}
};
