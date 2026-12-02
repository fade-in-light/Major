// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "SQLitePreparedStatement.h"

namespace ScenoRepo
{
	inline FString NewId()
	{
		return FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens);
	}

	inline int64 NowUnix()
	{
		return FDateTime::UtcNow().ToUnixTimestamp();
	}

	inline FString ReadString(const FSQLitePreparedStatement& Statement, const TCHAR* Column)
	{
		FString Value;
		Statement.GetColumnValueByName(Column, Value);
		return Value;
	}

	inline int32 ReadInt(const FSQLitePreparedStatement& Statement, const TCHAR* Column)
	{
		int32 Value = 0;
		Statement.GetColumnValueByName(Column, Value);
		return Value;
	}

	inline bool ReadBool(const FSQLitePreparedStatement& Statement, const TCHAR* Column)
	{
		return ReadInt(Statement, Column) != 0;
	}

	inline double ReadDouble(const FSQLitePreparedStatement& Statement, const TCHAR* Column)
	{
		double Value = 0.0;
		Statement.GetColumnValueByName(Column, Value);
		return Value;
	}

	inline float ReadFloat(const FSQLitePreparedStatement& Statement, const TCHAR* Column)
	{
		return static_cast<float>(ReadDouble(Statement, Column));
	}
}
