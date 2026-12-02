// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Net/DmxThread.h"
#include "Net/ScenoDmxBuffer.h"

/** Codes d'operation Art-Net utilises. */
namespace EScenoArtNetOpCode
{
	enum Type : uint16
	{
		Poll = 0x2000,
		PollReply = 0x2100,
		Dmx = 0x5000,
		Sync = 0x5200,
	};
}

/** Resultat du decodage d'un paquet ArtDmx (les slots pointent dans le paquet recu). */
struct FScenoArtNetDatagram
{
	/** Adresse de port 15 bits (Net << 8 | SubUni). */
	int32 PortAddress = 0;
	uint32 Sequence = 0;
	int32 NumSlots = 0;
	const uint8* Slots = nullptr;
	bool bPartial = false;
};

/**
 * Decodeur Art-Net 4.
 *
 * Verifie "Art-Net\0", l'OpCode, ProtVer 14, l'alignement de Length (pair) et la coherence
 * de la longueur annoncee avec la taille recue. ArtSync et ArtPoll sont reconnus pour la
 * decouverte et la synchronisation.
 */
class SCENOCORE_API FScenoArtNetParser
{
public:
	static constexpr int32 Port = 6454;
	static constexpr int32 HeaderSize = 18;
	static constexpr int32 MaxSlots = 512;

	static bool Parse(const uint8* Data, int32 Size, FScenoArtNetDatagram& Out);

	/** Construit un ArtDmx (tests, captures, banc de mesure). */
	static int32 BuildDmx(uint8* Out, int32 Capacity, int32 PortAddress, const uint8* Slots, int32 Count,
		uint32 Sequence);

	/** Construit un ArtPoll minimal. */
	static int32 BuildPoll(uint8* Out, int32 Capacity);

	/** OpCode d'un paquet Art-Net (0 si ce n'en est pas un). */
	static uint16 ReadOpCode(const uint8* Data, int32 Size);
};

/**
 * Recepteur Art-Net : socket UDP 6454 (unicast + broadcast), thread dedie, reponse ArtPoll
 * envoyee depuis le thread de reception (aucun aller-retour vers le game thread).
 */
class SCENOCORE_API FScenoArtNetReceiver : public FScenoDmxReceiver
{
public:
	explicit FScenoArtNetReceiver(FScenoDmxBuffer& InBuffer, int32 InFirstUniverse = 1, int32 InUniverseCount = 32);

	bool Start(FString& OutError);

	/** Nombre d'ArtPoll recus et replies envoyes. */
	uint64 GetPollReplyCount() const { return PollReplyCount.load(std::memory_order_relaxed); }

protected:
	virtual bool ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds) override;

private:
	int32 FirstUniverse;
	int32 UniverseCount;
	std::atomic<uint64> PollReplyCount{ 0 };
};
