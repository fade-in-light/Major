// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoZip.h"

#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	constexpr uint32 LocalHeaderSignature = 0x04034b50;
	constexpr uint32 CentralHeaderSignature = 0x02014b50;
	constexpr uint32 EndOfCentralDirectorySignature = 0x06054b50;
	constexpr int32 LocalHeaderSize = 30;
	constexpr int32 CentralHeaderSize = 46;
	constexpr int32 EndOfCentralDirectorySize = 22;
	constexpr int32 MaxEntries = 65535;

	void AppendU16(TArray<uint8>& Buffer, uint16 Value)
	{
		Buffer.Add(static_cast<uint8>(Value & 0xFF));
		Buffer.Add(static_cast<uint8>((Value >> 8) & 0xFF));
	}

	void AppendU32(TArray<uint8>& Buffer, uint32 Value)
	{
		AppendU16(Buffer, static_cast<uint16>(Value & 0xFFFF));
		AppendU16(Buffer, static_cast<uint16>((Value >> 16) & 0xFFFF));
	}

	void AppendBytes(TArray<uint8>& Buffer, const void* Data, int64 Size)
	{
		if (Size <= 0)
		{
			return;
		}
		const int32 Offset = Buffer.AddUninitialized(static_cast<int32>(Size));
		FMemory::Memcpy(Buffer.GetData() + Offset, Data, Size);
	}

	uint16 ReadU16(const TArray<uint8>& Buffer, int32 Offset)
	{
		return static_cast<uint16>(Buffer[Offset] | (Buffer[Offset + 1] << 8));
	}

	uint32 ReadU32(const TArray<uint8>& Buffer, int32 Offset)
	{
		return static_cast<uint32>(ReadU16(Buffer, Offset)) | (static_cast<uint32>(ReadU16(Buffer, Offset + 2)) << 16);
	}

	/** Heure et date au format MS-DOS utilise par les en-tetes ZIP. */
	void MakeDosTimestamp(uint16& OutTime, uint16& OutDate)
	{
		const FDateTime Now = FDateTime::Now();
		OutTime = static_cast<uint16>((Now.GetHour() << 11) | (Now.GetMinute() << 5) | (Now.GetSecond() / 2));
		OutDate = static_cast<uint16>(((Now.GetYear() - 1980) << 9) | (Now.GetMonth() << 5) | Now.GetDay());
	}

	struct FCentralEntry
	{
		FString Name;
		uint32 Crc = 0;
		uint32 Size = 0;
		uint32 LocalOffset = 0;
	};

	bool ParseArchive(const TArray<uint8>& File, TArray<FCentralEntry>& OutEntries, FString& OutError)
	{
		// Recherche de l'EOCD depuis la fin (commentaire d'au plus 65535 octets).
		int32 EndOffset = INDEX_NONE;
		const int32 SearchStart = FMath::Max(0, File.Num() - EndOfCentralDirectorySize - 65535);
		for (int32 Offset = File.Num() - EndOfCentralDirectorySize; Offset >= SearchStart; --Offset)
		{
			if (ReadU32(File, Offset) == EndOfCentralDirectorySignature)
			{
				EndOffset = Offset;
				break;
			}
		}

		if (EndOffset == INDEX_NONE)
		{
			OutError = TEXT("archive invalide : fin de repertoire central introuvable");
			return false;
		}

		const uint16 EntryCount = ReadU16(File, EndOffset + 10);
		const uint32 CentralOffset = ReadU32(File, EndOffset + 16);
		if (CentralOffset > static_cast<uint32>(File.Num()))
		{
			OutError = TEXT("archive invalide : repertoire central hors du fichier");
			return false;
		}

		int32 Cursor = static_cast<int32>(CentralOffset);
		for (int32 Index = 0; Index < EntryCount; ++Index)
		{
			if (Cursor + CentralHeaderSize > File.Num() || ReadU32(File, Cursor) != CentralHeaderSignature)
			{
				OutError = TEXT("archive invalide : entree de repertoire central illisible");
				return false;
			}

			FCentralEntry Entry;
			Entry.Crc = ReadU32(File, Cursor + 16);
			Entry.Size = ReadU32(File, Cursor + 24);
			const uint16 NameLength = ReadU16(File, Cursor + 28);
			const uint16 ExtraLength = ReadU16(File, Cursor + 30);
			const uint16 CommentLength = ReadU16(File, Cursor + 32);
			Entry.LocalOffset = ReadU32(File, Cursor + 42);

			const int32 NameOffset = Cursor + CentralHeaderSize;
			if (NameOffset + NameLength > File.Num())
			{
				OutError = TEXT("archive invalide : nom d'entree tronque");
				return false;
			}

			const FUTF8ToTCHAR Name(reinterpret_cast<const ANSICHAR*>(File.GetData() + NameOffset), NameLength);
			Entry.Name = FString(Name.Length(), Name.Get());
			OutEntries.Add(Entry);

			Cursor = NameOffset + NameLength + ExtraLength + CommentLength;
		}

		return true;
	}
}

bool ScenoZip::Write(const FString& ArchivePath, const TArray<FEntry>& Entries, FString& OutError)
{
	if (Entries.Num() > MaxEntries)
	{
		OutError = FString::Printf(TEXT("trop d'entrees pour un ZIP : %d"), Entries.Num());
		return false;
	}

	uint16 DosTime = 0;
	uint16 DosDate = 0;
	MakeDosTimestamp(DosTime, DosDate);

	TArray<uint8> Buffer;
	TArray<uint32> LocalOffsets;

	for (const FEntry& Entry : Entries)
	{
		const FTCHARToUTF8 NameUtf8(*Entry.Name);
		const uint32 Crc = FCrc::MemCrc32(Entry.Data.GetData(), Entry.Data.Num());

		LocalOffsets.Add(static_cast<uint32>(Buffer.Num()));
		AppendU32(Buffer, LocalHeaderSignature);
		AppendU16(Buffer, 20);                                   // version minimale
		AppendU16(Buffer, 0);                                    // drapeaux
		AppendU16(Buffer, 0);                                    // methode : store
		AppendU16(Buffer, DosTime);
		AppendU16(Buffer, DosDate);
		AppendU32(Buffer, Crc);
		AppendU32(Buffer, static_cast<uint32>(Entry.Data.Num()));
		AppendU32(Buffer, static_cast<uint32>(Entry.Data.Num()));
		AppendU16(Buffer, static_cast<uint16>(NameUtf8.Length()));
		AppendU16(Buffer, 0);                                    // extra
		AppendBytes(Buffer, NameUtf8.Get(), NameUtf8.Length());
		AppendBytes(Buffer, Entry.Data.GetData(), Entry.Data.Num());
	}

	const int32 CentralOffset = Buffer.Num();
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const FEntry& Entry = Entries[Index];
		const FTCHARToUTF8 NameUtf8(*Entry.Name);
		const uint32 Crc = FCrc::MemCrc32(Entry.Data.GetData(), Entry.Data.Num());

		AppendU32(Buffer, CentralHeaderSignature);
		AppendU16(Buffer, 20);                                   // version d'ecriture
		AppendU16(Buffer, 20);                                   // version minimale
		AppendU16(Buffer, 0);
		AppendU16(Buffer, 0);                                    // methode : store
		AppendU16(Buffer, DosTime);
		AppendU16(Buffer, DosDate);
		AppendU32(Buffer, Crc);
		AppendU32(Buffer, static_cast<uint32>(Entry.Data.Num()));
		AppendU32(Buffer, static_cast<uint32>(Entry.Data.Num()));
		AppendU16(Buffer, static_cast<uint16>(NameUtf8.Length()));
		AppendU16(Buffer, 0);                                    // extra
		AppendU16(Buffer, 0);                                    // commentaire
		AppendU16(Buffer, 0);                                    // disque
		AppendU16(Buffer, 0);                                    // attributs internes
		AppendU32(Buffer, 0);                                    // attributs externes
		AppendU32(Buffer, LocalOffsets[Index]);
		AppendBytes(Buffer, NameUtf8.Get(), NameUtf8.Length());
	}

	const int32 CentralSize = Buffer.Num() - CentralOffset;
	AppendU32(Buffer, EndOfCentralDirectorySignature);
	AppendU16(Buffer, 0);
	AppendU16(Buffer, 0);
	AppendU16(Buffer, static_cast<uint16>(Entries.Num()));
	AppendU16(Buffer, static_cast<uint16>(Entries.Num()));
	AppendU32(Buffer, static_cast<uint32>(CentralSize));
	AppendU32(Buffer, static_cast<uint32>(CentralOffset));
	AppendU16(Buffer, 0);

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(ArchivePath), true);
	if (!FFileHelper::SaveArrayToFile(Buffer, *ArchivePath))
	{
		OutError = FString::Printf(TEXT("ecriture de l'archive impossible : %s"), *ArchivePath);
		return false;
	}

	return true;
}

bool ScenoZip::Read(const FString& ArchivePath, TArray<FEntry>& OutEntries, FString& OutError)
{
	TArray<uint8> File;
	if (!FFileHelper::LoadFileToArray(File, *ArchivePath))
	{
		OutError = FString::Printf(TEXT("archive introuvable ou illisible : %s"), *ArchivePath);
		return false;
	}

	TArray<FCentralEntry> Entries;
	if (!ParseArchive(File, Entries, OutError))
	{
		return false;
	}

	for (const FCentralEntry& Entry : Entries)
	{
		const int32 LocalOffset = static_cast<int32>(Entry.LocalOffset);
		if (LocalOffset + LocalHeaderSize > File.Num() || ReadU32(File, LocalOffset) != LocalHeaderSignature)
		{
			OutError = FString::Printf(TEXT("archive invalide : entree '%s' sans en-tete local"), *Entry.Name);
			return false;
		}

		const uint16 Method = ReadU16(File, LocalOffset + 8);
		if (Method != 0)
		{
			OutError = FString::Printf(TEXT("archive invalide : compression non supportee pour '%s'"), *Entry.Name);
			return false;
		}

		const int32 NameLength = ReadU16(File, LocalOffset + 26);
		const int32 ExtraLength = ReadU16(File, LocalOffset + 28);
		const int32 DataOffset = LocalOffset + LocalHeaderSize + NameLength + ExtraLength;
		if (DataOffset + static_cast<int32>(Entry.Size) > File.Num())
		{
			OutError = FString::Printf(TEXT("archive invalide : donnees tronquees pour '%s'"), *Entry.Name);
			return false;
		}

		FEntry OutEntry;
		OutEntry.Name = Entry.Name;
		OutEntry.Data.Append(File.GetData() + DataOffset, Entry.Size);

		const uint32 Crc = FCrc::MemCrc32(OutEntry.Data.GetData(), OutEntry.Data.Num());
		if (Crc != Entry.Crc)
		{
			OutError = FString::Printf(TEXT("archive corrompue : CRC de '%s' invalide"), *Entry.Name);
			return false;
		}

		OutEntries.Add(MoveTemp(OutEntry));
	}

	return true;
}

bool ScenoZip::ListNames(const FString& ArchivePath, TArray<FString>& OutNames, FString& OutError)
{
	TArray<uint8> File;
	if (!FFileHelper::LoadFileToArray(File, *ArchivePath))
	{
		OutError = FString::Printf(TEXT("archive introuvable ou illisible : %s"), *ArchivePath);
		return false;
	}

	TArray<FCentralEntry> Entries;
	if (!ParseArchive(File, Entries, OutError))
	{
		return false;
	}

	for (const FCentralEntry& Entry : Entries)
	{
		OutNames.Add(Entry.Name);
	}
	return true;
}
