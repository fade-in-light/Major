// Copyright Epic Games, Inc. All Rights Reserved.

#include "Project/ScenoProjectLock.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScenoDataLog.h"

namespace
{
	const TCHAR* PidKey = TEXT("pid=");
	const TCHAR* SessionKey = TEXT("session=");
	const TCHAR* TimeKey = TEXT("time=");

	/** Valeur d'une ligne `cle=valeur` du fichier de verrou. */
	FString ReadValue(const FString& Content, const TCHAR* Key)
	{
		const int32 Start = Content.Find(Key, ESearchCase::CaseSensitive);
		if (Start == INDEX_NONE)
		{
			return FString();
		}

		const int32 KeyLength = FCString::Strlen(Key);
		const int32 LineEnd = Content.Find(TEXT("\n"), ESearchCase::CaseSensitive,
			ESearchDir::FromStart, Start);
		const int32 Length = LineEnd == INDEX_NONE ? MAX_int32 : LineEnd - Start - KeyLength;
		return Content.Mid(Start + KeyLength, Length).TrimStartAndEnd();
	}
}

FScenoProjectLock::FScenoProjectLock()
	: SessionId(FGuid::NewGuid().ToString(EGuidFormats::Digits))
{
}

FScenoProjectLock::~FScenoProjectLock()
{
	Release();
}

int32 FScenoProjectLock::StaleAfterSeconds()
{
	return 12 * 60 * 60;
}

FString FScenoProjectLock::LockPathFor(const FString& ArchivePath)
{
	return ArchivePath + TEXT(".lock");
}

FString FScenoProjectLock::Describe(const FString& ArchivePath)
{
	FString Content;
	const FString LockPath = LockPathFor(ArchivePath);
	if (!FFileHelper::LoadFileToString(Content, *LockPath))
	{
		return FString();
	}
	return Content.TrimStartAndEnd();
}

bool FScenoProjectLock::Acquire(const FString& ArchivePath, FString& OutError)
{
	OutError.Reset();

	if (ArchivePath.IsEmpty())
	{
		OutError = TEXT("chemin d'archive vide");
		return false;
	}

	if (IsHeld() && HeldArchive.Equals(ArchivePath, ESearchCase::IgnoreCase))
	{
		return true;
	}

	const FString LockPath = LockPathFor(ArchivePath);
	if (IFileManager::Get().FileExists(*LockPath))
	{
		FString Content;
		FFileHelper::LoadFileToString(Content, *LockPath);

		const uint32 OwnerPid = static_cast<uint32>(FCString::Atoi(*ReadValue(Content, PidKey)));
		const FString OwnerSession = ReadValue(Content, SessionKey);
		const int64 OwnerTime = FCString::Atoi64(*ReadValue(Content, TimeKey));
		const int64 Now = FDateTime::UtcNow().ToUnixTimestamp();

		const bool bSameProcess = OwnerPid == FPlatformProcess::GetCurrentProcessId();
		const bool bExpired = OwnerTime > 0 && (Now - OwnerTime) > StaleAfterSeconds();
		const bool bOurs = bSameProcess && OwnerSession.Equals(SessionId, ESearchCase::IgnoreCase);

		// Meme processus mais autre session : deux fenetres sur la meme archive.
		const bool bConflictingSession = bSameProcess && !bOurs;

		if (!bExpired && (bConflictingSession || (!bSameProcess && OwnerPid != 0)))
		{
			// Un pid d'un autre processus n'est pas verifiable sans API systeme : on reste
			// conservateur et on refuse tant que le verrou n'a pas expire.
			OutError = FString::Printf(
				TEXT("archive verrouillee par une autre session (pid=%u, session=%s, depuis %lld s)"),
				OwnerPid, *OwnerSession, Now - OwnerTime);
			UE_LOG(LogScenoData, Warning, TEXT("[ScenoProject] verrou refuse : %s"), *OutError);
			return false;
		}

		UE_LOG(LogScenoData, Display, TEXT("[ScenoProject] verrou orphelin repris : %s"), *ArchivePath);
	}

	Release();

	// Le verrou ne cree jamais d'arborescence : un dossier absent est une erreur
	// d'enregistrement, pas une invitation a le fabriquer.
	const FString Directory = FPaths::GetPath(LockPath);
	if (!Directory.IsEmpty() && !IFileManager::Get().DirectoryExists(*Directory))
	{
		OutError = FString::Printf(TEXT("dossier d'archive inexistant : %s"), *Directory);
		UE_LOG(LogScenoData, Warning, TEXT("[ScenoProject] %s"), *OutError);
		return false;
	}

	const FString Content = FString::Printf(TEXT("%s%u\n%s%s\n%s%lld\n"),
		PidKey, FPlatformProcess::GetCurrentProcessId(),
		SessionKey, *SessionId,
		TimeKey, FDateTime::UtcNow().ToUnixTimestamp());

	if (!FFileHelper::SaveStringToFile(Content, *LockPath))
	{
		OutError = FString::Printf(TEXT("ecriture du verrou impossible : %s"), *LockPath);
		UE_LOG(LogScenoData, Warning, TEXT("[ScenoProject] %s"), *OutError);
		return false;
	}

	HeldArchive = ArchivePath;
	UE_LOG(LogScenoData, Display, TEXT("[ScenoProject] verrou pris : %s"), *ArchivePath);
	return true;
}

bool FScenoProjectLock::IsOwnLockFile(const FString& LockPath) const
{
	FString Content;
	if (!FFileHelper::LoadFileToString(Content, *LockPath))
	{
		return false;
	}
	const uint32 OwnerPid = static_cast<uint32>(FCString::Atoi(*ReadValue(Content, PidKey)));
	const FString OwnerSession = ReadValue(Content, SessionKey);
	return OwnerPid == FPlatformProcess::GetCurrentProcessId()
		&& OwnerSession.Equals(SessionId, ESearchCase::IgnoreCase);
}

void FScenoProjectLock::Release()
{
	if (!IsHeld())
	{
		return;
	}

	const FString LockPath = LockPathFor(HeldArchive);
	if (IsOwnLockFile(LockPath))
	{
		IFileManager::Get().Delete(*LockPath, false, true, true);
		UE_LOG(LogScenoData, Display, TEXT("[ScenoProject] verrou relache : %s"), *HeldArchive);
	}
	HeldArchive.Reset();
}
