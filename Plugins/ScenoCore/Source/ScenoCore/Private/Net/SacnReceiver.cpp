// Copyright Epic Games, Inc. All Rights Reserved.

#include "Net/SacnReceiver.h"

#include "Interfaces/IPv4/IPv4Address.h"

namespace
{
	/** Identifiant ACN : "ASC-E1.17" + 3 octets nuls (offset 4 dans le paquet). */
	const uint8 SacnAcnIdentifier[12] = { 'A', 'S', 'C', '-', 'E', '1', '.', '1', '7', 0, 0, 0 };

	constexpr int32 OffsetPreamble = 0;
	constexpr int32 OffsetAcnId = 4;
	constexpr int32 OffsetRootFlagsLength = 16;
	constexpr int32 OffsetRootVector = 18;
	constexpr int32 OffsetCid = 22;
	constexpr int32 OffsetFramingFlagsLength = 38;
	constexpr int32 OffsetFramingVector = 40;
	constexpr int32 OffsetSourceName = 44;
	constexpr int32 OffsetPriority = 108;
	constexpr int32 OffsetSyncAddress = 109;
	constexpr int32 OffsetSequence_Sacn = 111;
	constexpr int32 OffsetOptions = 112;
	constexpr int32 OffsetUniverse = 113;
	constexpr int32 OffsetDmpFlagsLength = 115;
	constexpr int32 OffsetDmpVector = 117;
	constexpr int32 OffsetAddressType = 118;
	constexpr int32 OffsetFirstAddress = 119;
	constexpr int32 OffsetAddressIncrement = 121;
	constexpr int32 OffsetValueCount = 123;
	constexpr int32 OffsetSlots = 125;

	constexpr uint32 VectorRootE131Data = 0x00000004;
	constexpr uint32 VectorFramingData = 0x00000002;
	constexpr uint8 DmpVectorSetProperty = 0x02;
	constexpr uint8 DmpAddressTypeAbsolute = 0xA1;

	FORCEINLINE uint16 ReadBE16_Sacn(const uint8* Data)
	{
		return static_cast<uint16>((static_cast<uint16>(Data[0]) << 8) | Data[1]);
	}

	FORCEINLINE uint32 ReadBE32(const uint8* Data)
	{
		return (static_cast<uint32>(Data[0]) << 24) | (static_cast<uint32>(Data[1]) << 16) |
			(static_cast<uint32>(Data[2]) << 8) | static_cast<uint32>(Data[3]);
	}

	FORCEINLINE void WriteBE16_Sacn(uint8* Data, uint16 Value)
	{
		Data[0] = static_cast<uint8>((Value >> 8) & 0xFF);
		Data[1] = static_cast<uint8>(Value & 0xFF);
	}

	FORCEINLINE void WriteBE32(uint8* Data, uint32 Value)
	{
		Data[0] = static_cast<uint8>((Value >> 24) & 0xFF);
		Data[1] = static_cast<uint8>((Value >> 16) & 0xFF);
		Data[2] = static_cast<uint8>((Value >> 8) & 0xFF);
		Data[3] = static_cast<uint8>(Value & 0xFF);
	}

}

bool FScenoSacnParser::Parse(const uint8* Data, int32 Size, FScenoSacnDatagram& Out)
{
	Out = FScenoSacnDatagram();

	if (Data == nullptr || Size < HeaderSize)
	{
		return false;
	}

	// 1. Identifiant ACN.
	if (FMemory::Memcmp(Data + OffsetAcnId, SacnAcnIdentifier, sizeof(SacnAcnIdentifier)) != 0)
	{
		return false;
	}

	// 2. Vecteur racine = E1.31 DATA.
	if (ReadBE32(Data + OffsetRootVector) != VectorRootE131Data)
	{
		return false;
	}

	// 3. Couche framing (DATA, pas EXTENDED_SYNCHRONIZATION).
	if (ReadBE32(Data + OffsetFramingVector) != VectorFramingData)
	{
		return false;
	}

	// 4. Couche DMP.
	if (Data[OffsetDmpVector] != DmpVectorSetProperty || Data[OffsetAddressType] != DmpAddressTypeAbsolute)
	{
		return false;
	}

	const int32 DeclaredCount = static_cast<int32>(ReadBE16_Sacn(Data + OffsetValueCount)) - 1;
	const int32 AvailableBytes = Size - OffsetSlots;
	if (DeclaredCount <= 0 || AvailableBytes <= 0)
	{
		return false;
	}

	// Un paquet tronque (moins d'octets que la longueur annoncee) est rejete.
	const int32 NumSlots = FMath::Min3(DeclaredCount, AvailableBytes, MaxSlots);
	if (NumSlots < DeclaredCount && AvailableBytes < DeclaredCount)
	{
		return false;
	}

	Out.Universe = static_cast<int32>(ReadBE16_Sacn(Data + OffsetUniverse));
	Out.Priority = static_cast<int32>(Data[OffsetPriority]);
	Out.Sequence = static_cast<uint32>(Data[OffsetSequence_Sacn]);
	Out.NumSlots = NumSlots;
	Out.Slots = Data + OffsetSlots;
	Out.bSynchronized = ReadBE16_Sacn(Data + OffsetSyncAddress) != 0;
	return true;
}

int32 FScenoSacnParser::Build(uint8* Out, int32 Capacity, int32 Universe, const uint8* Slots, int32 Count,
	uint32 Sequence, int32 Priority, const ANSICHAR* SourceName)
{
	if (Out == nullptr)
	{
		return 0;
	}

	const int32 Clamped = FMath::Clamp(Count, 0, MaxSlots);
	const int32 PacketSize = HeaderSize + Clamped;
	if (Capacity < PacketSize || Universe < 0 || Universe > 0xFFFF)
	{
		return 0;
	}

	FMemory::Memzero(Out, static_cast<SIZE_T>(PacketSize));

	// Preambule / postambule / identifiant ACN.
	WriteBE16_Sacn(Out + OffsetPreamble, 0x0010);
	FMemory::Memcpy(Out + OffsetAcnId, SacnAcnIdentifier, sizeof(SacnAcnIdentifier));

	// Couche racine.
	WriteBE16_Sacn(Out + OffsetRootFlagsLength, static_cast<uint16>(0x7000 | ((PacketSize - 16) & 0x0FFF)));
	WriteBE32(Out + OffsetRootVector, VectorRootE131Data);
	// CID fixe (identite de la source de test).
	for (int32 Index = 0; Index < 16; ++Index)
	{
		Out[OffsetCid + Index] = static_cast<uint8>(0x5C + Index * 3);
	}

	// Couche framing.
	WriteBE16_Sacn(Out + OffsetFramingFlagsLength, static_cast<uint16>(0x7000 | ((PacketSize - 38) & 0x0FFF)));
	WriteBE32(Out + OffsetFramingVector, VectorFramingData);

	const ANSICHAR* Name = SourceName != nullptr ? SourceName : "ScenoSuite";
	FCStringAnsi::Strncpy(reinterpret_cast<ANSICHAR*>(Out + OffsetSourceName), Name, 63);

	Out[OffsetPriority] = static_cast<uint8>(FMath::Clamp(Priority, 0, 200));
	WriteBE16_Sacn(Out + OffsetSyncAddress, 0);
	Out[OffsetSequence_Sacn] = static_cast<uint8>(Sequence & 0xFF);
	Out[OffsetOptions] = 0;
	WriteBE16_Sacn(Out + OffsetUniverse, static_cast<uint16>(Universe));

	// Couche DMP.
	WriteBE16_Sacn(Out + OffsetDmpFlagsLength, static_cast<uint16>(0x7000 | ((PacketSize - 115) & 0x0FFF)));
	Out[OffsetDmpVector] = DmpVectorSetProperty;
	Out[OffsetAddressType] = DmpAddressTypeAbsolute;
	WriteBE16_Sacn(Out + OffsetFirstAddress, 0);
	WriteBE16_Sacn(Out + OffsetAddressIncrement, 1);
	WriteBE16_Sacn(Out + OffsetValueCount, static_cast<uint16>(Clamped + 1));

	if (Slots != nullptr && Clamped > 0)
	{
		FMemory::Memcpy(Out + OffsetSlots, Slots, static_cast<SIZE_T>(Clamped));
	}

	return PacketSize;
}

FIPv4Address FScenoSacnParser::GetMulticastAddress(int32 Universe)
{
	return FIPv4Address(239, 255,
		static_cast<uint8>((Universe >> 8) & 0xFF),
		static_cast<uint8>(Universe & 0xFF));
}

FScenoSacnReceiver::FScenoSacnReceiver(FScenoDmxBuffer& InBuffer, int32 InFirstUniverse, int32 InUniverseCount)
	: FScenoDmxReceiver(InBuffer, EScenoDmxProtocol::Sacn, FScenoSacnParser::Port)
	, FirstUniverse(InFirstUniverse)
	, UniverseCount(FMath::Clamp(InUniverseCount, 1, FScenoDmxBuffer::MaxUniverses))
{
}

bool FScenoSacnReceiver::Start(FString& OutError)
{
	TArray<FIPv4Address> Groups;
	Groups.Reserve(UniverseCount);
	for (int32 Index = 0; Index < UniverseCount; ++Index)
	{
		Groups.Add(FScenoSacnParser::GetMulticastAddress(FirstUniverse + Index));
	}
	return FScenoDmxReceiver::Start(Groups, OutError);
}

bool FScenoSacnReceiver::ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds)
{
	FScenoSacnDatagram Datagram;
	if (!FScenoSacnParser::Parse(Data, Size, Datagram))
	{
		return false;
	}

	const int32 BufferIndex = Datagram.Universe - FirstUniverse;
	if (BufferIndex < 0 || BufferIndex >= FScenoDmxBuffer::MaxUniverses)
	{
		return false;
	}

	if (!Buffer.Write(BufferIndex, Datagram.Slots, Datagram.NumSlots, Datagram.Sequence,
		EScenoDmxProtocol::Sacn, ReceiveSeconds))
	{
		return false;
	}
	NoteFrame(BufferIndex, Datagram.Slots, Datagram.NumSlots);
	return true;
}
