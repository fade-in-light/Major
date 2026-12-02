// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include <atomic>

/** Protocole source d'une trame DMX. */
enum class EScenoDmxProtocol : uint8
{
	Sacn = 0,
	ArtNet = 1,
};

/** Origine textuelle d'un protocole (logs / UI). */
namespace ScenoDmx
{
	inline const TCHAR* ProtocolName(EScenoDmxProtocol Protocol)
	{
		return Protocol == EScenoDmxProtocol::Sacn ? TEXT("sACN") : TEXT("Art-Net");
	}
}

/**
 * Une trame DMX (jusqu'a 512 slots) telle que recue, avec ses metadonnees de reception.
 * Copie a la lecture : jamais de pointeur vers un tampon en cours d'ecriture.
 */
struct FScenoDmxUniverse
{
	static constexpr int32 MaxSlots = 512;

	uint8 Slots[MaxSlots] = {};
	/** Numero de sequence du protocole (8 bits pour sACN comme pour Art-Net, 0 = non renseigne). */
	uint32 Sequence = 0;
	/** Horodatage de reception (FPlatformTime::Seconds) : sert a mesurer la latence d'application. */
	double TimestampSeconds = 0.0;
	int32 NumSlots = 0;
	EScenoDmxProtocol Source = EScenoDmxProtocol::Sacn;
	bool bValid = false;

	/** Slot a une adresse 1..512 (0 si hors bornes ou slot non recu). */
	uint8 GetSlot(int32 Address1Based) const;
};

/**
 * Double buffer a 512 univers (meme limite que le patch : un vrai show depasse 32).
 *
 * Chaque univers possede DEUX trames completes : le thread recepteur ecrit toujours dans la
 * trame inactive, puis bascule l'index actif par un echange atomique. Le thread de rendu copie
 * la trame active et verifie que l'index n'a pas change pendant la copie (seqlock) : il ne lit
 * donc jamais une trame en cours d'ecriture.
 *
 * Aucune allocation n'est faite dans Write/Read : tout est prealloue.
 * Un seul thread ecrivain par univers est attendu (un thread de reception par protocole).
 */
class SCENOCORE_API FScenoDmxBuffer
{
public:
	static constexpr int32 MaxUniverses = 512;

	FScenoDmxBuffer() = default;
	FScenoDmxBuffer(const FScenoDmxBuffer&) = delete;
	FScenoDmxBuffer& operator=(const FScenoDmxBuffer&) = delete;

	/**
	 * Publie une trame. Count est borne a 512, le reste des slots est remis a zero
	 * (comportement DMX : un slot non transmis retombe a 0).
	 * @return false si l'univers ou le tampon est invalide.
	 */
	bool Write(int32 Universe, const uint8* Data, int32 Count, uint32 Sequence,
		EScenoDmxProtocol Source, double TimestampSeconds);

	/** Copie coherente de l'univers. @return false si l'univers n'a jamais ete ecrit. */
	bool Read(int32 Universe, FScenoDmxUniverse& Out) const;

	/** Lecture d'un slot unique, avec la meme garantie de coherence. */
	bool ReadSlot(int32 Universe, int32 Address1Based, uint8& OutValue) const;

	/** Vrai si l'univers a deja recu au moins une trame valide. */
	bool IsUniverseValid(int32 Universe) const;

	uint64 GetWriteCount() const { return WriteCount.load(std::memory_order_relaxed); }
	uint64 GetReadCount() const { return ReadCount.load(std::memory_order_relaxed); }
	uint64 GetTornReadCount() const { return TornReadCount.load(std::memory_order_relaxed); }
	uint32 GetLostSequenceCount() const { return LostSequences.load(std::memory_order_relaxed); }

	/** Nombre d'univers ayant recu au moins une trame. */
	int32 GetValidUniverseCount() const;

private:
	struct FUniverseSlot
	{
		FScenoDmxUniverse Buffers[2];
		std::atomic<int32> Active{ 0 };
		uint32 LastSequence = 0;
	};

	FUniverseSlot Universes[MaxUniverses];
	mutable std::atomic<uint64> WriteCount{ 0 };
	mutable std::atomic<uint64> ReadCount{ 0 };
	mutable std::atomic<uint64> TornReadCount{ 0 };
	mutable std::atomic<uint32> LostSequences{ 0 };
};
