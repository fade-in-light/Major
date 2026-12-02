// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Interfaces/IPv4/IPv4Address.h"
#include "Net/ArtNetReceiver.h"
#include "Net/SacnReceiver.h"
#include "Net/ScenoDmxBuffer.h"

namespace ScenoDmxTest
{
	static void FillSlots(uint8* Slots, int32 Count, uint8 Seed)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Slots[Index] = static_cast<uint8>((Seed + Index) & 0xFF);
		}
	}
}

/** sACN : un paquet construit par l'encodeur est decode a l'identique. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDmxSacnParseTest,
	"Sceno.Dmx.Sacn.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDmxSacnParseTest::RunTest(const FString& Parameters)
{
	uint8 Slots[512];
	ScenoDmxTest::FillSlots(Slots, 512, 7);

	uint8 Packet[1024];
	const int32 Size = FScenoSacnParser::Build(Packet, sizeof(Packet), 17, Slots, 512, 42, 150);
	TestTrue(TEXT("paquet sACN construit"), Size > FScenoSacnParser::HeaderSize);
	TestEqual(TEXT("taille annoncee"), Size, FScenoSacnParser::HeaderSize + 512);

	FScenoSacnDatagram Datagram;
	TestTrue(TEXT("paquet accepte"), FScenoSacnParser::Parse(Packet, Size, Datagram));
	TestEqual(TEXT("univers"), Datagram.Universe, 17);
	TestEqual(TEXT("priorite"), Datagram.Priority, 150);
	TestEqual(TEXT("sequence"), static_cast<int32>(Datagram.Sequence), 42);
	TestEqual(TEXT("slots"), Datagram.NumSlots, 512);
	TestEqual(TEXT("premier slot"), static_cast<int32>(Datagram.Slots[0]), 7);
	TestEqual(TEXT("dernier slot"), static_cast<int32>(Datagram.Slots[511]), static_cast<int32>((7 + 511) & 0xFF));
	return true;
}

/** sACN : paquets tronques, d'un autre protocole ou d'un autre vecteur rejetes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDmxSacnRejectTest,
	"Sceno.Dmx.Sacn.RejectInvalid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDmxSacnRejectTest::RunTest(const FString& Parameters)
{
	uint8 Slots[64];
	ScenoDmxTest::FillSlots(Slots, 64, 0);

	uint8 Packet[1024];
	const int32 Size = FScenoSacnParser::Build(Packet, sizeof(Packet), 1, Slots, 64, 1);
	TestTrue(TEXT("paquet valide construit"), Size > 0);

	FScenoSacnDatagram Datagram;
	TestFalse(TEXT("paquet vide rejete"), FScenoSacnParser::Parse(nullptr, 0, Datagram));
	TestFalse(TEXT("en-tete incomplet rejete"), FScenoSacnParser::Parse(Packet, 40, Datagram));
	TestFalse(TEXT("paquet tronque rejete"), FScenoSacnParser::Parse(Packet, Size - 20, Datagram));

	uint8 Corrupted[1024];
	FMemory::Memcpy(Corrupted, Packet, static_cast<SIZE_T>(Size));
	Corrupted[4] = 'X';
	TestFalse(TEXT("identifiant ACN invalide rejete"), FScenoSacnParser::Parse(Corrupted, Size, Datagram));

	FMemory::Memcpy(Corrupted, Packet, static_cast<SIZE_T>(Size));
	Corrupted[21] = 0xFF; // vecteur racine different
	TestFalse(TEXT("vecteur racine inconnu rejete"), FScenoSacnParser::Parse(Corrupted, Size, Datagram));

	FMemory::Memcpy(Corrupted, Packet, static_cast<SIZE_T>(Size));
	Corrupted[117] = 0x03; // vecteur DMP different
	TestFalse(TEXT("vecteur DMP inconnu rejete"), FScenoSacnParser::Parse(Corrupted, Size, Datagram));

	// Multicast : 239.255.<hi>.<lo>.
	const FIPv4Address Group = FScenoSacnParser::GetMulticastAddress(0x0102);
	TestEqual(TEXT("multicast octet 3"), static_cast<int32>(Group.A), static_cast<int32>(239));
	TestEqual(TEXT("multicast octet 4"), static_cast<int32>(Group.B), static_cast<int32>(255));
	TestEqual(TEXT("multicast hi"), static_cast<int32>(Group.C), static_cast<int32>(1));
	TestEqual(TEXT("multicast lo"), static_cast<int32>(Group.D), static_cast<int32>(2));
	return true;
}

/** Art-Net : adresse de port 15 bits (Net / Sub-Net / Universe). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDmxArtNetParseTest,
	"Sceno.Dmx.ArtNet.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDmxArtNetParseTest::RunTest(const FString& Parameters)
{
	uint8 Slots[128];
	ScenoDmxTest::FillSlots(Slots, 128, 3);

	// Net=1, Sub-Net=2, Universe=3 -> adresse 1<<8 | 2<<4 | 3 = 291.
	const int32 PortAddress = (1 << 8) | (2 << 4) | 3;

	uint8 Packet[1024];
	const int32 Size = FScenoArtNetParser::BuildDmx(Packet, sizeof(Packet), PortAddress, Slots, 128, 9);
	TestTrue(TEXT("paquet ArtDmx construit"), Size > 0);
	TestEqual(TEXT("taille paquet"), Size, FScenoArtNetParser::HeaderSize + 128);

	FScenoArtNetDatagram Datagram;
	TestTrue(TEXT("paquet accepte"), FScenoArtNetParser::Parse(Packet, Size, Datagram));
	TestEqual(TEXT("adresse de port"), Datagram.PortAddress, PortAddress);
	TestEqual(TEXT("sequence"), static_cast<int32>(Datagram.Sequence), 9);
	TestEqual(TEXT("slots"), Datagram.NumSlots, 128);
	TestEqual(TEXT("premier slot"), static_cast<int32>(Datagram.Slots[0]), 3);

	TestEqual(TEXT("opcode relu"), static_cast<int32>(FScenoArtNetParser::ReadOpCode(Packet, Size)),
		static_cast<int32>(EScenoArtNetOpCode::Dmx));

	// Rejets.
	TestFalse(TEXT("paquet vide rejete"), FScenoArtNetParser::Parse(nullptr, 0, Datagram));
	TestFalse(TEXT("paquet tronque rejete"), FScenoArtNetParser::Parse(Packet, 20, Datagram));

	uint8 Corrupted[1024];
	FMemory::Memcpy(Corrupted, Packet, static_cast<SIZE_T>(Size));
	Corrupted[0] = 'X';
	TestFalse(TEXT("identifiant Art-Net invalide rejete"), FScenoArtNetParser::Parse(Corrupted, Size, Datagram));

	FMemory::Memcpy(Corrupted, Packet, static_cast<SIZE_T>(Size));
	Corrupted[11] = 13; // ProtVer 13 : refuse (Art-Net 4 exige 14)
	TestFalse(TEXT("ProtVer anterieur rejete"), FScenoArtNetParser::Parse(Corrupted, Size, Datagram));

	FMemory::Memcpy(Corrupted, Packet, static_cast<SIZE_T>(Size));
	Corrupted[16] = 0;
	Corrupted[17] = 129; // longueur impaire
	TestFalse(TEXT("longueur impaire rejetee"), FScenoArtNetParser::Parse(Corrupted, Size, Datagram));

	TestEqual(TEXT("longueur paire refusee a la construction"),
		FScenoArtNetParser::BuildDmx(Packet, sizeof(Packet), 1, Slots, 127, 1), 0);
	return true;
}

/** Double buffer : coherence des trames, comptage des sequences manquantes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDmxBufferTest,
	"Sceno.Dmx.Buffer.DoubleBuffer",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDmxBufferTest::RunTest(const FString& Parameters)
{
	FScenoDmxBuffer Buffer;

	FScenoDmxUniverse Snapshot;
	TestFalse(TEXT("univers jamais ecrit"), Buffer.Read(0, Snapshot));
	TestFalse(TEXT("univers hors bornes"), Buffer.Write(FScenoDmxBuffer::MaxUniverses, nullptr, 0, 1,
		EScenoDmxProtocol::Sacn, 0.0));

	uint8 Slots[512];
	ScenoDmxTest::FillSlots(Slots, 512, 11);
	TestTrue(TEXT("premiere ecriture"), Buffer.Write(3, Slots, 512, 1, EScenoDmxProtocol::Sacn, 100.0));

	TestTrue(TEXT("lecture apres ecriture"), Buffer.Read(3, Snapshot));
	TestEqual(TEXT("univers marque valide"), Buffer.GetValidUniverseCount(), 1);
	TestEqual(TEXT("slot 1"), static_cast<int32>(Snapshot.GetSlot(1)), 11);
	TestEqual(TEXT("slot 512"), static_cast<int32>(Snapshot.GetSlot(512)), static_cast<int32>((11 + 511) & 0xFF));
	TestEqual(TEXT("slot hors bornes"), static_cast<int32>(Snapshot.GetSlot(513)), 0);
	TestTrue(TEXT("horodatage conserve"), FMath::IsNearlyEqual(Snapshot.TimestampSeconds, 100.0));

	// Sequence suivante : aucune perte.
	Buffer.Write(3, Slots, 512, 2, EScenoDmxProtocol::Sacn, 101.0);
	TestEqual(TEXT("aucune perte sur sequence continue"), Buffer.GetLostSequenceCount(), 0u);

	// Sequence 2 -> 5 : deux trames manquantes.
	Buffer.Write(3, Slots, 512, 5, EScenoDmxProtocol::Sacn, 102.0);
	TestEqual(TEXT("deux pertes detectees"), Buffer.GetLostSequenceCount(), 2u);

	// Lecture repetee : jamais de lecture dechiree en pratique (un seul thread ecrivain ici).
	for (int32 Index = 0; Index < 100; ++Index)
	{
		ScenoDmxTest::FillSlots(Slots, 512, static_cast<uint8>(Index));
		Buffer.Write(0, Slots, 512, static_cast<uint32>(Index + 1), EScenoDmxProtocol::ArtNet, 200.0 + Index);
		Buffer.Read(0, Snapshot);
	}
	TestEqual(TEXT("aucune lecture dechiree"), Buffer.GetTornReadCount(), 0u);
	// 3 ecritures sur l'univers 3 + 100 sur l'univers 0.
	TestEqual(TEXT("ecritures comptees"), Buffer.GetWriteCount(), 103u);
	return true;
}

/** Trame partielle : les slots non transmis retombent a zero (comportement DMX). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDmxPartialFrameTest,
	"Sceno.Dmx.Buffer.PartialFrame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDmxPartialFrameTest::RunTest(const FString& Parameters)
{
	FScenoDmxBuffer Buffer;

	uint8 Slots[512];
	ScenoDmxTest::FillSlots(Slots, 512, 200);
	Buffer.Write(0, Slots, 512, 1, EScenoDmxProtocol::ArtNet, 1.0);

	// Trame partielle de 32 slots seulement.
	uint8 Partial[32];
	ScenoDmxTest::FillSlots(Partial, 32, 50);
	Buffer.Write(0, Partial, 32, 2, EScenoDmxProtocol::ArtNet, 2.0);

	FScenoDmxUniverse Snapshot;
	TestTrue(TEXT("lecture"), Buffer.Read(0, Snapshot));
	TestEqual(TEXT("32 slots recus"), Snapshot.NumSlots, 32);
	TestEqual(TEXT("slot 32 conserve"), static_cast<int32>(Snapshot.GetSlot(32)), 81);
	TestEqual(TEXT("slot 33 remis a zero"), static_cast<int32>(Snapshot.GetSlot(33)), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
