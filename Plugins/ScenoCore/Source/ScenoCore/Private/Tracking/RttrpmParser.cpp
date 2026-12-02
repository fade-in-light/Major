// Copyright Epic Games, Inc. All Rights Reserved.

#include "Tracking/RttrpmParser.h"

namespace
{
	/** Types de paquets et de modules RTTrPM. */
	constexpr uint8 PacketTypeTrackables = 0x02;
	constexpr uint8 ModuleTrackable = 0x01;
	constexpr uint8 ModuleExtendedTrackable = 0x02;
	constexpr uint8 ModuleCentroid = 0x04;
	constexpr uint8 ModuleRotationQuaternion = 0x07;
	constexpr uint8 ModuleTimestamp = 0x0B;

	constexpr int32 HeaderSize = 9;
	constexpr int32 MaxTrackables = 128;

	FORCEINLINE uint16 ReadU16BE_Rttrpm(const uint8* Data)
	{
		return static_cast<uint16>((static_cast<uint16>(Data[0]) << 8) | static_cast<uint16>(Data[1]));
	}

	FORCEINLINE uint32 ReadU32BE_Rttrpm(const uint8* Data)
	{
		return (static_cast<uint32>(Data[0]) << 24) | (static_cast<uint32>(Data[1]) << 16)
			| (static_cast<uint32>(Data[2]) << 8) | static_cast<uint32>(Data[3]);
	}

	FORCEINLINE int32 ReadI32BE(const uint8* Data)
	{
		return static_cast<int32>(ReadU32BE_Rttrpm(Data));
	}

	FORCEINLINE float ReadF32BE_Rttrpm(const uint8* Data)
	{
		const uint32 Raw = ReadU32BE_Rttrpm(Data);
		float Value = 0.f;
		FMemory::Memcpy(&Value, &Raw, sizeof(Value));
		return Value;
	}

	FORCEINLINE double ReadF64BE(const uint8* Data)
	{
		const uint64 Raw = (static_cast<uint64>(ReadU32BE_Rttrpm(Data)) << 32) | static_cast<uint64>(ReadU32BE_Rttrpm(Data + 4));
		double Value = 0.0;
		FMemory::Memcpy(&Value, &Raw, sizeof(Value));
		return Value;
	}

	FORCEINLINE FVector ReadVectorBE(const uint8* Data)
	{
		return FVector(ReadF32BE_Rttrpm(Data), ReadF32BE_Rttrpm(Data + 4), ReadF32BE_Rttrpm(Data + 8));
	}
}

bool FScenoRttrpmParser::Parse(const uint8* Data, int32 Size, FScenoRttrpmFrame& OutFrame)
{
	OutFrame = FScenoRttrpmFrame();

	if (Data == nullptr || Size < HeaderSize || Size > MaxPacketSize)
	{
		return false;
	}

	if (FMemory::Memcmp(Data, "RTTrPM", 6) != 0)
	{
		return false;
	}

	const uint8 PacketType = Data[6];
	const uint16 PacketSize = ReadU16BE_Rttrpm(Data + 7);
	if (PacketType != PacketTypeTrackables || PacketSize < HeaderSize || PacketSize > Size)
	{
		return false;
	}

	FScenoRttrpmTrackable Current;
	bool bHasCurrent = false;

	auto FlushCurrent = [&OutFrame, &Current, &bHasCurrent]()
	{
		if (bHasCurrent)
		{
			OutFrame.Trackables.Add(Current);
			bHasCurrent = false;
		}
	};

	int32 Offset = HeaderSize;
	while (Offset + 3 <= PacketSize)
	{
		const uint8 ModuleType = Data[Offset];
		const uint16 ModuleSize = ReadU16BE_Rttrpm(Data + Offset + 1);
		if (ModuleSize < 3 || Offset + ModuleSize > PacketSize)
		{
			return false;
		}

		const uint8* Payload = Data + Offset + 3;
		const int32 PayloadSize = ModuleSize - 3;

		switch (ModuleType)
		{
		case ModuleTrackable:
			if (PayloadSize >= 4 && OutFrame.Trackables.Num() < MaxTrackables)
			{
				FlushCurrent();
				Current = FScenoRttrpmTrackable();
				Current.Id = ReadI32BE(Payload);
				bHasCurrent = true;
			}
			break;

		case ModuleExtendedTrackable:
			if (PayloadSize >= 8 && OutFrame.Trackables.Num() < MaxTrackables)
			{
				FlushCurrent();
				Current = FScenoRttrpmTrackable();
				Current.Id = ReadI32BE(Payload);
				Current.TrackerId = ReadI32BE(Payload + 4);
				bHasCurrent = true;
			}
			break;

		case ModuleCentroid:
			if (PayloadSize >= 12 && bHasCurrent)
			{
				Current.Position = ReadVectorBE(Payload);
				Current.bHasPosition = true;
			}
			break;

		case ModuleRotationQuaternion:
			if (PayloadSize >= 16 && bHasCurrent)
			{
				Current.Rotation = FQuat(ReadF32BE_Rttrpm(Payload), ReadF32BE_Rttrpm(Payload + 4),
					ReadF32BE_Rttrpm(Payload + 8), ReadF32BE_Rttrpm(Payload + 12));
				Current.bHasRotation = true;
			}
			break;

		case ModuleTimestamp:
			if (PayloadSize >= 8)
			{
				OutFrame.TimestampSeconds = ReadF64BE(Payload);
			}
			break;

		default:
			// Module non gere : ignore, sa taille permet de poursuivre la lecture.
			break;
		}

		Offset += ModuleSize;
	}

	FlushCurrent();
	return true;
}

int32 FScenoRttrpmParser::BuildTrackablePacket(uint8* Buffer, int32 Capacity,
	const TArray<FScenoRttrpmTrackable>& Trackables, double TimestampSeconds)
{
	if (Buffer == nullptr || Capacity < HeaderSize)
	{
		return 0;
	}

	int32 Offset = HeaderSize;
	bool bValid = true;

	auto WriteU16 = [Buffer, Capacity, &Offset, &bValid](uint16 Value)
	{
		if (Offset + 2 > Capacity) { bValid = false; return; }
		Buffer[Offset++] = static_cast<uint8>(Value >> 8);
		Buffer[Offset++] = static_cast<uint8>(Value & 0xFF);
	};

	auto WriteU32 = [Buffer, Capacity, &Offset, &bValid](uint32 Value)
	{
		if (Offset + 4 > Capacity) { bValid = false; return; }
		for (int32 Shift = 24; Shift >= 0; Shift -= 8)
		{
			Buffer[Offset++] = static_cast<uint8>((Value >> Shift) & 0xFF);
		}
	};

	auto WriteF32 = [&WriteU32](float Value)
	{
		uint32 Raw = 0;
		FMemory::Memcpy(&Raw, &Value, sizeof(Raw));
		WriteU32(Raw);
	};

	auto WriteF64 = [&WriteU32](double Value)
	{
		uint64 Raw = 0;
		FMemory::Memcpy(&Raw, &Value, sizeof(Raw));
		WriteU32(static_cast<uint32>(Raw >> 32));
		WriteU32(static_cast<uint32>(Raw & 0xFFFFFFFFULL));
	};

	auto BeginModule = [Buffer, Capacity, &Offset, &bValid](uint8 Type)
	{
		if (Offset + 3 > Capacity) { bValid = false; return -1; }
		const int32 HeaderOffset = Offset;
		Buffer[Offset++] = Type;
		Buffer[Offset++] = 0;
		Buffer[Offset++] = 0;
		return HeaderOffset;
	};

	auto EndModule = [Buffer, &Offset](int32 HeaderOffset)
	{
		const int32 ModuleSize = Offset - HeaderOffset;
		Buffer[HeaderOffset + 1] = static_cast<uint8>((ModuleSize >> 8) & 0xFF);
		Buffer[HeaderOffset + 2] = static_cast<uint8>(ModuleSize & 0xFF);
	};

	// Module timestamp (global au paquet).
	if (TimestampSeconds > 0.0)
	{
		const int32 TimestampModule = BeginModule(ModuleTimestamp);
		if (TimestampModule >= 0)
		{
			WriteF64(TimestampSeconds);
			EndModule(TimestampModule);
		}
	}

	for (int32 Index = 0; Index < Trackables.Num() && Index < MaxTrackables && bValid; ++Index)
	{
		const FScenoRttrpmTrackable& Trackable = Trackables[Index];

		const int32 TrackableModule = BeginModule(ModuleTrackable);
		if (TrackableModule < 0)
		{
			break;
		}
		WriteU32(static_cast<uint32>(Trackable.Id));
		EndModule(TrackableModule);

		const int32 PositionModule = BeginModule(ModuleCentroid);
		if (PositionModule < 0)
		{
			break;
		}
		WriteF32(static_cast<float>(Trackable.Position.X));
		WriteF32(static_cast<float>(Trackable.Position.Y));
		WriteF32(static_cast<float>(Trackable.Position.Z));
		EndModule(PositionModule);

		const int32 RotationModule = BeginModule(ModuleRotationQuaternion);
		if (RotationModule < 0)
		{
			break;
		}
		WriteF32(static_cast<float>(Trackable.Rotation.X));
		WriteF32(static_cast<float>(Trackable.Rotation.Y));
		WriteF32(static_cast<float>(Trackable.Rotation.Z));
		WriteF32(static_cast<float>(Trackable.Rotation.W));
		EndModule(RotationModule);
	}

	if (!bValid)
	{
		return 0;
	}

	FMemory::Memcpy(Buffer, "RTTrPM", 6);
	Buffer[6] = PacketTypeTrackables;
	Buffer[7] = static_cast<uint8>((Offset >> 8) & 0xFF);
	Buffer[8] = static_cast<uint8>(Offset & 0xFF);
	return Offset;
}
