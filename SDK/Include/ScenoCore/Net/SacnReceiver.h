// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Net/DmxThread.h"
#include "Net/ScenoDmxBuffer.h"

/** Resultat du decodage d'un paquet sACN (les slots pointent dans le paquet recu). */
struct FScenoSacnDatagram
{
	int32 Universe = 0;
	int32 Priority = 0;
	uint32 Sequence = 0;
	int32 NumSlots = 0;
	const uint8* Slots = nullptr;
	bool bSynchronized = false;
};

/**
 * Decodeur sACN (ANSI E1.31 / ACN).
 *
 * Verifie l'identifiant ACN, le vecteur racine E1.31 DATA, le vecteur de framing et le vecteur
 * DMP, puis extrait univers, priorite, sequence et slots. Les paquets tronques, d'un autre
 * protocole ou d'une autre version sont rejetes sans exception.
 */
class SCENOCORE_API FScenoSacnParser
{
public:
	static constexpr int32 Port = 5568;
	/** En-tete complet avant le premier slot. */
	static constexpr int32 HeaderSize = 125;
	static constexpr int32 MaxSlots = 512;

	/** Decode un paquet. @return false si le paquet n'est pas un sACN E1.31 DATA valide. */
	static bool Parse(const uint8* Data, int32 Size, FScenoSacnDatagram& Out);

	/**
	 * Construit un paquet sACN complet (utilise par les tests, la generation de captures
	 * et le banc de mesure).
	 * @return taille du paquet, ou 0 si le tampon est trop petit.
	 */
	static int32 Build(uint8* Out, int32 Capacity, int32 Universe, const uint8* Slots, int32 Count,
		uint32 Sequence, int32 Priority = 100, const ANSICHAR* SourceName = "ScenoSuite");

	/** Adresse multicast d'un univers : 239.255.<hi>.<lo>. */
	static FIPv4Address GetMulticastAddress(int32 Universe);
};

/**
 * Recepteur sACN : socket UDP 5568, abonnement multicast de chaque univers configure,
 * thread de reception dedie, publication dans le double buffer.
 */
class SCENOCORE_API FScenoSacnReceiver : public FScenoDmxReceiver
{
public:
	explicit FScenoSacnReceiver(FScenoDmxBuffer& InBuffer, int32 InFirstUniverse = 1, int32 InUniverseCount = 32);

	/** Demarre la reception (groupes multicast 5568 pour chaque univers). */
	bool Start(FString& OutError);

protected:
	virtual bool ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds) override;

private:
	int32 FirstUniverse;
	int32 UniverseCount;
};
