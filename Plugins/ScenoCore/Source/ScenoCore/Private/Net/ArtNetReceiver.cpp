// Copyright Epic Games, Inc. All Rights Reserved.

#include "Net/ArtNetReceiver.h"

#include "Interfaces/IPv4/IPv4Address.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

namespace
{
	/** "Art-Net\0" (8 octets). */
	const uint8 ArtNetId[8] = { 'A', 'r', 't', '-', 'N', 'e', 't', 0 };

	constexpr int32 OffsetOpCode = 8;
	constexpr int32 OffsetProtVerHi = 10;
	constexpr int32 OffsetProtVerLo = 11;
	constexpr int32 OffsetSequence = 12;
	constexpr int32 OffsetPhysical = 13;
	constexpr int32 OffsetSubUni = 14;
	constexpr int32 OffsetNet = 15;
	constexpr int32 OffsetLength = 16;
	constexpr int32 OffsetDmxSlots = 18;

	constexpr uint8 ProtVerMajor = 0;
	constexpr uint8 ProtVerMinor = 14;

	FORCEINLINE uint16 ReadLE16(const uint8* Data)
	{
		return static_cast<uint16>(Data[0] | (static_cast<uint16>(Data[1]) << 8));
	}

	FORCEINLINE void WriteLE16(uint8* Data, uint16 Value)
	{
		Data[0] = static_cast<uint8>(Value & 0xFF);
		Data[1] = static_cast<uint8>((Value >> 8) & 0xFF);
	}

	FORCEINLINE void WriteBE16(uint8* Data, uint16 Value)
	{
		Data[0] = static_cast<uint8>((Value >> 8) & 0xFF);
		Data[1] = static_cast<uint8>(Value & 0xFF);
	}

	FORCEINLINE uint16 ReadBE16(const uint8* Data)
	{
		return static_cast<uint16>((static_cast<uint16>(Data[0]) << 8) | Data[1]);
	}
}

uint16 FScenoArtNetParser::ReadOpCode(const uint8* Data, int32 Size)
{
	if (Data == nullptr || Size < OffsetOpCode + 2)
	{
		return 0;
	}
	if (FMemory::Memcmp(Data, ArtNetId, sizeof(ArtNetId)) != 0)
	{
		return 0;
	}
	return ReadLE16(Data + OffsetOpCode);
}

bool FScenoArtNetParser::Parse(const uint8* Data, int32 Size, FScenoArtNetDatagram& Out)
{
	Out = FScenoArtNetDatagram();

	if (Data == nullptr || Size < HeaderSize)
	{
		return false;
	}
	if (FMemory::Memcmp(Data, ArtNetId, sizeof(ArtNetId)) != 0)
	{
		return false;
	}
	if (ReadLE16(Data + OffsetOpCode) != EScenoArtNetOpCode::Dmx)
	{
		return false;
	}

	// ProtVer doit etre >= 14 (Art-Net 4).
	if (Data[OffsetProtVerHi] != ProtVerMajor || Data[OffsetProtVerLo] < ProtVerMinor)
	{
		return false;
	}

	const int32 DeclaredLength = static_cast<int32>(ReadBE16(Data + OffsetLength));
	if (DeclaredLength <= 0 || (DeclaredLength % 2) != 0 || DeclaredLength > MaxSlots)
	{
		return false;
	}

	const int32 AvailableBytes = Size - OffsetDmxSlots;
	if (AvailableBytes <= 0)
	{
		return false;
	}

	// Longueur annoncee > octets recus : paquet tronque, rejete.
	if (DeclaredLength > AvailableBytes)
	{
		return false;
	}

	// Adresse de port 15 bits : Net (7 bits) << 8 | SubUni (Sub-Net bas, Universe haut).
	const int32 Net = Data[OffsetNet] & 0x7F;
	const int32 SubUni = Data[OffsetSubUni];
	const int32 SubNet = SubUni & 0x0F;
	const int32 UniverseNibble = (SubUni >> 4) & 0x0F;

	Out.PortAddress = (Net << 8) | (SubNet << 4) | UniverseNibble;
	Out.Sequence = static_cast<uint32>(Data[OffsetSequence]);
	Out.NumSlots = FMath::Min(DeclaredLength, MaxSlots);
	Out.Slots = Data + OffsetDmxSlots;
	Out.bPartial = DeclaredLength < MaxSlots;
	return true;
}

int32 FScenoArtNetParser::BuildDmx(uint8* Out, int32 Capacity, int32 PortAddress, const uint8* Slots, int32 Count,
	uint32 Sequence)
{
	if (Out == nullptr)
	{
		return 0;
	}

	const int32 Clamped = FMath::Clamp(Count, 0, MaxSlots);
	if ((Clamped % 2) != 0)
	{
		return 0; // Art-Net impose une longueur paire.
	}

	const int32 PacketSize = HeaderSize + Clamped;
	if (Capacity < PacketSize || PortAddress < 0 || PortAddress > 0x7FFF)
	{
		return 0;
	}

	FMemory::Memzero(Out, static_cast<SIZE_T>(PacketSize));

	FMemory::Memcpy(Out, ArtNetId, sizeof(ArtNetId));
	WriteLE16(Out + OffsetOpCode, EScenoArtNetOpCode::Dmx);
	Out[OffsetProtVerHi] = ProtVerMajor;
	Out[OffsetProtVerLo] = ProtVerMinor;
	Out[OffsetSequence] = static_cast<uint8>(Sequence & 0xFF);
	Out[OffsetPhysical] = 0;

	const int32 Net = (PortAddress >> 8) & 0x7F;
	const int32 SubNet = (PortAddress >> 4) & 0x0F;
	const int32 UniverseNibble = PortAddress & 0x0F;
	Out[OffsetSubUni] = static_cast<uint8>(((UniverseNibble & 0x0F) << 4) | (SubNet & 0x0F));
	Out[OffsetNet] = static_cast<uint8>(Net);
	WriteBE16(Out + OffsetLength, static_cast<uint16>(Clamped));

	if (Slots != nullptr && Clamped > 0)
	{
		FMemory::Memcpy(Out + OffsetDmxSlots, Slots, static_cast<SIZE_T>(Clamped));
	}

	return PacketSize;
}

int32 FScenoArtNetParser::BuildPoll(uint8* Out, int32 Capacity)
{
	constexpr int32 PollSize = 14;
	if (Out == nullptr || Capacity < PollSize)
	{
		return 0;
	}
	FMemory::Memzero(Out, static_cast<SIZE_T>(PollSize));
	FMemory::Memcpy(Out, ArtNetId, sizeof(ArtNetId));
	WriteLE16(Out + OffsetOpCode, EScenoArtNetOpCode::Poll);
	Out[OffsetProtVerHi] = ProtVerMajor;
	Out[OffsetProtVerLo] = ProtVerMinor;
	Out[12] = 0; // TalkToMe
	Out[13] = 0; // Priority
	return PollSize;
}

FScenoArtNetReceiver::FScenoArtNetReceiver(FScenoDmxBuffer& InBuffer, int32 InFirstUniverse, int32 InUniverseCount)
	: FScenoDmxReceiver(InBuffer, EScenoDmxProtocol::ArtNet, FScenoArtNetParser::Port)
	, FirstUniverse(InFirstUniverse)
	, UniverseCount(FMath::Clamp(InUniverseCount, 1, FScenoDmxBuffer::MaxUniverses))
{
}

bool FScenoArtNetReceiver::Start(FString& OutError)
{
	// Art-Net n'utilise pas de multicast : le port 6454 suffit (unicast + broadcast).
	TArray<FIPv4Address> NoGroups;
	return FScenoDmxReceiver::Start(NoGroups, OutError);
}

bool FScenoArtNetReceiver::ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds)
{
	const uint16 OpCode = FScenoArtNetParser::ReadOpCode(Data, Size);
	if (OpCode == EScenoArtNetOpCode::Poll)
	{
		// Reponse minimale d'ArtPollReply, envoyee directement depuis ce thread.
		uint8 Reply[239] = {};
		FMemory::Memcpy(Reply, ArtNetId, sizeof(ArtNetId));
		WriteLE16(Reply + OffsetOpCode, EScenoArtNetOpCode::PollReply);
		FMemory::Memcpy(Reply + 10, "ScenoSuite", 10);
		Reply[26] = 0; // NetSwitch
		Reply[27] = 0; // SubSwitch
		WriteBE16(Reply + 172, 1); // NumPorts
		Reply[174] = 0x80; // Port 0 : sortie DMX
		Reply[182] = 0; // SwOut
		Reply[190] = 0; // GoodOutput
		Reply[211] = 0; // Status2

		if (FSocket* ReceiveSocket = GetSocket())
		{
			ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
			if (SocketSubsystem != nullptr)
			{
				TSharedRef<FInternetAddr> Broadcast = SocketSubsystem->CreateInternetAddr();
				Broadcast->SetBroadcastAddress();
				Broadcast->SetPort(FScenoArtNetParser::Port);
				int32 Sent = 0;
				if (ReceiveSocket->SendTo(Reply, sizeof(Reply), Sent, *Broadcast))
				{
					PollReplyCount.fetch_add(1, std::memory_order_relaxed);
				}
			}
		}
		return false; // Un ArtPoll ne porte pas de DMX : il n'est pas publie dans le buffer.
	}

	if (OpCode == EScenoArtNetOpCode::Sync)
	{
		// ArtSync : la synchronisation de sortie n'est pas encore appliquee cote rendu.
		return false;
	}

	FScenoArtNetDatagram Datagram;
	if (!FScenoArtNetParser::Parse(Data, Size, Datagram))
	{
		return false;
	}

	const int32 BufferIndex = Datagram.PortAddress - FirstUniverse;
	if (BufferIndex < 0 || BufferIndex >= UniverseCount)
	{
		return false;
	}

	if (!Buffer.Write(BufferIndex, Datagram.Slots, Datagram.NumSlots, Datagram.Sequence,
		EScenoDmxProtocol::ArtNet, ReceiveSeconds))
	{
		return false;
	}
	NoteFrame(BufferIndex, Datagram.Slots, Datagram.NumSlots);
	return true;
}
