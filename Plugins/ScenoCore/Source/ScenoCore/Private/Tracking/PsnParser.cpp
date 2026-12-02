// Copyright Epic Games, Inc. All Rights Reserved.

#include "Tracking/PsnParser.h"

#include "Tracking/ScenoTrackingLog.h"

DEFINE_LOG_CATEGORY(LogScenoTracking);

namespace
{
	/** Identifiants de chunks PSN (sous-ensemble 2.x, ordre reseau). */
	constexpr uint16 ChunkInfo = 0x0000;
	constexpr uint16 ChunkInfoSystemName = 0x0002;
	constexpr uint16 ChunkInfoSystemVersion = 0x0003;
	constexpr uint16 ChunkInfoTrackerList = 0x0004;
	constexpr uint16 ChunkInfoTrackerName = 0x0005;
	constexpr uint16 ChunkData = 0x0001;
	constexpr uint16 ChunkDataTimestamp = 0x0006;
	constexpr uint16 ChunkDataTrackerList = 0x0007;
	constexpr uint16 TrackerPosition = 0x0009;
	constexpr uint16 TrackerSpeed = 0x000A;
	constexpr uint16 TrackerAcceleration = 0x000B;
	constexpr uint16 TrackerTargetPosition = 0x000C;
	constexpr uint16 TrackerOrientation = 0x000D;
	constexpr uint16 TrackerChannel = 0x000E;

	/** Nombre maximal de trackers retenus par paquet (protection contre un flux aberrant). */
	constexpr int32 MaxTrackers = 128;

	FORCEINLINE int32 Align4(int32 Value) { return (Value + 3) & ~3; }

	FORCEINLINE uint16 ReadU16BE_Psn(const uint8* Data)
	{
		return static_cast<uint16>((static_cast<uint16>(Data[0]) << 8) | static_cast<uint16>(Data[1]));
	}

	FORCEINLINE uint32 ReadU32BE(const uint8* Data)
	{
		return (static_cast<uint32>(Data[0]) << 24) | (static_cast<uint32>(Data[1]) << 16)
			| (static_cast<uint32>(Data[2]) << 8) | static_cast<uint32>(Data[3]);
	}

	FORCEINLINE float ReadF32BE(const uint8* Data)
	{
		const uint32 Raw = ReadU32BE(Data);
		float Value = 0.f;
		FMemory::Memcpy(&Value, &Raw, sizeof(Value));
		return Value;
	}

	/**
	 * Parcourt une chaine de chunks (id uint16, longueur uint16, charge utile alignee sur 4).
	 * @return false si une longueur deborde du tampon.
	 */
	bool WalkChunks(const uint8* Data, int32 Size, int32 Start,
		const TFunctionRef<bool(uint16 Id, const uint8* Payload, int32 Length)>& Visit)
	{
		int32 Offset = Start;
		while (Offset + 4 <= Size)
		{
			const uint16 Id = ReadU16BE_Psn(Data + Offset);
			const uint16 Length = ReadU16BE_Psn(Data + Offset + 2);
			if (Offset + 4 + Length > Size)
			{
				return false;
			}

			if (!Visit(Id, Data + Offset + 4, Length))
			{
				return false;
			}

			// Les chunks sont alignes sur 4 octets par rapport au debut de leur liste :
			// la longueur declaree exclut le remplissage.
			Offset = Start + Align4(Offset + 4 + Length - Start);
		}
		return true;
	}

	/** Chaine PSN : caracteres UTF-16 en ordre reseau, terminee par 0. */
	FString DecodeUtf16BE(const uint8* Data, int32 Length)
	{
		FString Result;
		Result.Reserve(Length / 2);
		for (int32 Index = 0; Index + 1 < Length; Index += 2)
		{
			const uint16 Code = ReadU16BE_Psn(Data + Index);
			if (Code == 0)
			{
				break;
			}
			Result.AppendChar(static_cast<TCHAR>(Code));
		}
		return Result;
	}

	/** Ecriture de paquets PSN (chunks imbriques, longueurs patchees a la fermeture). */
	class FChunkWriter
	{
	public:
		FChunkWriter(uint8* InBuffer, int32 InCapacity)
			: Buffer(InBuffer)
			, Capacity(InCapacity)
		{
		}

		int32 GetSize() const { return Offset; }
		bool IsValid() const { return bValid; }

		bool BeginPacket()
		{
			if (!Reserve(6))
			{
				return false;
			}
			FMemory::Memcpy(Buffer, "psn", 4);
			Offset = 4;
			WriteU16(FScenoPsnParser::PacketVersion);
			return true;
		}

		void PushChunk(uint16 Id)
		{
			if (StackTop >= MaxDepth)
			{
				bValid = false;
				return;
			}
			if (!Reserve(4))
			{
				return;
			}

			Stack[StackTop++] = Offset;
			WriteU16(Id);
			WriteU16(0);
		}

		void PopChunk()
		{
			if (StackTop <= 0)
			{
				bValid = false;
				return;
			}

			const int32 Start = Stack[--StackTop];
			const int32 Length = Offset - Start - 4;
			if (Length < 0 || Length > 0xFFFF)
			{
				bValid = false;
				return;
			}

			Buffer[Start + 2] = static_cast<uint8>(Length >> 8);
			Buffer[Start + 3] = static_cast<uint8>(Length & 0xFF);

			// Remplissage d'alignement relatif au debut du chunk : non compte dans la
			// longueur declaree, il rend le prochain chunk aligne sur 4 octets.
			while (((Offset - Start) & 3) != 0)
			{
				if (!Reserve(1))
				{
					return;
				}
				Buffer[Offset++] = 0;
			}
		}

		void WriteU16(uint16 Value)
		{
			if (!Reserve(2))
			{
				return;
			}
			Buffer[Offset++] = static_cast<uint8>(Value >> 8);
			Buffer[Offset++] = static_cast<uint8>(Value & 0xFF);
		}

		void WriteU32(uint32 Value)
		{
			if (!Reserve(4))
			{
				return;
			}
			for (int32 Shift = 24; Shift >= 0; Shift -= 8)
			{
				Buffer[Offset++] = static_cast<uint8>((Value >> Shift) & 0xFF);
			}
		}

		void WriteF32(float Value)
		{
			uint32 Raw = 0;
			FMemory::Memcpy(&Raw, &Value, sizeof(Raw));
			WriteU32(Raw);
		}

		void WriteVector(const FVector& Value)
		{
			WriteF32(static_cast<float>(Value.X));
			WriteF32(static_cast<float>(Value.Y));
			WriteF32(static_cast<float>(Value.Z));
		}

		void WriteQuaternion(const FQuat& Value)
		{
			WriteF32(static_cast<float>(Value.X));
			WriteF32(static_cast<float>(Value.Y));
			WriteF32(static_cast<float>(Value.Z));
			WriteF32(static_cast<float>(Value.W));
		}

		void WriteString(const FString& Value)
		{
			for (const TCHAR Character : Value)
			{
				WriteU16(static_cast<uint16>(Character));
			}
			WriteU16(0);
		}

	private:
		bool Reserve(int32 Bytes)
		{
			if (bValid && Offset + Bytes > Capacity)
			{
				bValid = false;
			}
			return bValid;
		}

		static constexpr int32 MaxDepth = 8;
		uint8* Buffer = nullptr;
		int32 Capacity = 0;
		int32 Offset = 0;
		int32 Stack[MaxDepth] = {};
		int32 StackTop = 0;
		bool bValid = true;
	};
}

bool FScenoPsnParser::Parse(const uint8* Data, int32 Size, FScenoPsnFrame& OutFrame)
{
	OutFrame = FScenoPsnFrame();

	if (Data == nullptr || Size < 6 || Size > MaxPacketSize)
	{
		return false;
	}

	// En-tete : "psn" + version. Les chunks INFO/DATA sont communs a PSN 1.x et 2.x.
	if (Data[0] != 'p' || Data[1] != 's' || Data[2] != 'n')
	{
		return false;
	}

	return WalkChunks(Data, Size, 6, [&OutFrame](uint16 Id, const uint8* Payload, int32 Length)
	{
		if (Id == ChunkInfo)
		{
			OutFrame.bHasInfo = true;
			return WalkChunks(Payload, Length, 0, [&OutFrame](uint16 SubId, const uint8* Sub, int32 SubLength)
			{
				if (SubId == ChunkInfoSystemName)
				{
					OutFrame.ServerName = DecodeUtf16BE(Sub, SubLength);
				}
				else if (SubId == ChunkInfoSystemVersion)
				{
					OutFrame.ServerVersion = DecodeUtf16BE(Sub, SubLength);
				}
				else if (SubId == ChunkInfoTrackerList)
				{
					WalkChunks(Sub, SubLength, 0, [&OutFrame](uint16 TrackerId, const uint8* TrackerData, int32 TrackerLength)
					{
						WalkChunks(TrackerData, TrackerLength, 0, [&OutFrame](uint16 FieldId, const uint8* Field, int32 FieldLength)
						{
							if (FieldId == ChunkInfoTrackerName)
							{
								OutFrame.TrackerNames.Add(DecodeUtf16BE(Field, FieldLength));
							}
							return true;
						});
						return true;
					});
				}
				return true;
			});
		}

		if (Id == ChunkData)
		{
			OutFrame.bHasData = true;
			return WalkChunks(Payload, Length, 0, [&OutFrame](uint16 SubId, const uint8* Sub, int32 SubLength)
			{
				if (SubId == ChunkDataTimestamp && SubLength >= 8)
				{
					const uint32 Seconds = ReadU32BE(Sub);
					const uint32 Fraction = ReadU32BE(Sub + 4);
					OutFrame.TimestampUsec = static_cast<uint64>(Seconds) * 1000000ULL
						+ ((static_cast<uint64>(Fraction) * 1000000ULL) >> 32);
				}
				else if (SubId == ChunkDataTrackerList)
				{
					WalkChunks(Sub, SubLength, 0, [&OutFrame](uint16 TrackerId, const uint8* TrackerData, int32 TrackerLength)
					{
						if (OutFrame.Trackers.Num() >= MaxTrackers)
						{
							return true;
						}

						FScenoPsnTracker Tracker;
						Tracker.Id = static_cast<int32>(TrackerId & 0x7FFF);
						WalkChunks(TrackerData, TrackerLength, 0, [&Tracker](uint16 FieldId, const uint8* Field, int32 FieldLength)
						{
							switch (FieldId)
							{
							case TrackerPosition:
								if (FieldLength >= 12)
								{
									Tracker.Position = FVector(ReadF32BE(Field), ReadF32BE(Field + 4), ReadF32BE(Field + 8));
								}
								break;
							case TrackerSpeed:
								if (FieldLength >= 12)
								{
									Tracker.Speed = FVector(ReadF32BE(Field), ReadF32BE(Field + 4), ReadF32BE(Field + 8));
								}
								break;
							case TrackerAcceleration:
								if (FieldLength >= 12)
								{
									Tracker.Acceleration = FVector(ReadF32BE(Field), ReadF32BE(Field + 4), ReadF32BE(Field + 8));
								}
								break;
							case TrackerTargetPosition:
								if (FieldLength >= 12)
								{
									Tracker.TargetPosition = FVector(ReadF32BE(Field), ReadF32BE(Field + 4), ReadF32BE(Field + 8));
								}
								break;
							case TrackerOrientation:
								if (FieldLength >= 16)
								{
									Tracker.Orientation = FQuat(ReadF32BE(Field), ReadF32BE(Field + 4),
										ReadF32BE(Field + 8), ReadF32BE(Field + 12));
								}
								break;
							case TrackerChannel:
								for (int32 Index = 0; Index + 4 <= FieldLength; Index += 4)
								{
									Tracker.Channels.Add(ReadF32BE(Field + Index));
								}
								break;
							default:
								break;
							}
							return true;
						});

						OutFrame.Trackers.Add(MoveTemp(Tracker));
						return true;
					});
				}
				return true;
			});
		}

		// Chunk inconnu : ignore (longueur deja validee par WalkChunks).
		return true;
	});
}

int32 FScenoPsnParser::BuildInfo(uint8* Buffer, int32 Capacity, const FString& SystemName,
	const TArray<FString>& TrackerNames, const FString& SystemVersion)
{
	if (Buffer == nullptr)
	{
		return 0;
	}

	FChunkWriter Writer(Buffer, Capacity);
	if (!Writer.BeginPacket())
	{
		return 0;
	}

	Writer.PushChunk(ChunkInfo);
	{
		Writer.PushChunk(ChunkInfoSystemName);
		Writer.WriteString(SystemName);
		Writer.PopChunk();

		Writer.PushChunk(ChunkInfoSystemVersion);
		Writer.WriteString(SystemVersion);
		Writer.PopChunk();

		Writer.PushChunk(ChunkInfoTrackerList);
		for (int32 Index = 0; Index < TrackerNames.Num() && Index < MaxTrackers; ++Index)
		{
			Writer.PushChunk(static_cast<uint16>(0x1000 + Index));
			Writer.PushChunk(ChunkInfoTrackerName);
			Writer.WriteString(TrackerNames[Index]);
			Writer.PopChunk();
			Writer.PopChunk();
		}
		Writer.PopChunk();
	}
	Writer.PopChunk();

	return Writer.IsValid() ? Writer.GetSize() : 0;
}

int32 FScenoPsnParser::BuildData(uint8* Buffer, int32 Capacity, const TArray<FScenoPsnTracker>& Trackers,
	uint64 TimestampUsec)
{
	if (Buffer == nullptr)
	{
		return 0;
	}

	FChunkWriter Writer(Buffer, Capacity);
	if (!Writer.BeginPacket())
	{
		return 0;
	}

	Writer.PushChunk(ChunkData);
	{
		Writer.PushChunk(ChunkDataTimestamp);
		Writer.WriteU32(static_cast<uint32>(TimestampUsec / 1000000ULL));
		Writer.WriteU32(static_cast<uint32>(((TimestampUsec % 1000000ULL) << 32) / 1000000ULL));
		Writer.PopChunk();

		Writer.PushChunk(ChunkDataTrackerList);
		for (int32 Index = 0; Index < Trackers.Num() && Index < MaxTrackers; ++Index)
		{
			const FScenoPsnTracker& Tracker = Trackers[Index];

			Writer.PushChunk(static_cast<uint16>(Tracker.Id & 0x7FFF));
			{
				Writer.PushChunk(TrackerPosition);
				Writer.WriteVector(Tracker.Position);
				Writer.PopChunk();

				Writer.PushChunk(TrackerSpeed);
				Writer.WriteVector(Tracker.Speed);
				Writer.PopChunk();

				Writer.PushChunk(TrackerAcceleration);
				Writer.WriteVector(Tracker.Acceleration);
				Writer.PopChunk();

				Writer.PushChunk(TrackerTargetPosition);
				Writer.WriteVector(Tracker.TargetPosition);
				Writer.PopChunk();

				Writer.PushChunk(TrackerOrientation);
				Writer.WriteQuaternion(Tracker.Orientation);
				Writer.PopChunk();

				if (Tracker.Channels.Num() > 0)
				{
					Writer.PushChunk(TrackerChannel);
					for (const float Channel : Tracker.Channels)
					{
						Writer.WriteF32(Channel);
					}
					Writer.PopChunk();
				}
			}
			Writer.PopChunk();
		}
		Writer.PopChunk();
	}
	Writer.PopChunk();

	return Writer.IsValid() ? Writer.GetSize() : 0;
}
