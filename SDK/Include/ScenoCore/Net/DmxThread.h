// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "Net/ScenoDmxBuffer.h"
#include "Net/ScenoDmxLog.h"

class FSocket;
class FRunnableThread;
class FInternetAddr;
struct FIPv4Address;

/**
 * Thread de reception DMX generique.
 *
 * Un socket UDP dedie par instance (un par protocole), non bloquant, buffer de reception
 * augmente pour absorber les rafales. La boucle ne journalise pas et n'alloue pas : elle
 * decode dans un tampon prealloue et publie la trame dans le double buffer.
 *
 * Les sous-classes implementent ParsePacket() (sACN / Art-Net).
 */
class SCENOCORE_API FScenoDmxReceiver : public FRunnable
{
public:
	/** Statistiques de reception (lues depuis le game thread). */
	struct FStats
	{
		uint64 Packets = 0;
		uint64 Bytes = 0;
		uint64 MalformedPackets = 0;
		/** Fraction du temps passe dans la boucle de reception (0..1, mesuree sur ce thread). */
		double CpuFraction = 0.0;
		/** Trames appliquees au modele de canaux (cote thread de reception). */
		uint64 AppliedFrames = 0;
	};

	/**
	 * Appele depuis le thread de reception des qu'une trame est publiee dans le buffer, avec
	 * l'horodatage de reception. C'est ici que les canaux patches sont appliques :
	 * l'application ne depend donc pas de la cadence du game thread.
	 */
	using FFrameCallback = TFunction<void(int32 BufferIndex, const uint8* Slots, int32 Count, double ReceiveSeconds)>;

	/** Installe le hook d'application (a appeler avant Start). */
	void SetFrameCallback(FFrameCallback InCallback) { FrameCallback = MoveTemp(InCallback); }

	FScenoDmxReceiver(FScenoDmxBuffer& InBuffer, EScenoDmxProtocol InProtocol, int32 InPort);
	virtual ~FScenoDmxReceiver();

	/**
	 * Ouvre le socket et demarre le thread.
	 * @param MulticastGroups groupes a rejoindre (vide = unicast/broadcast seulement)
	 * @param OutError message d'erreur explicite (port occupe, socket indisponible...)
	 */
	bool Start(const TArray<FIPv4Address>& MulticastGroups, FString& OutError);

	//~ FRunnable
	virtual void Stop() override;

	bool IsRunning() const { return Thread != nullptr; }
	EScenoDmxProtocol GetProtocol() const { return Protocol; }
	int32 GetPort() const { return Port; }
	FStats GetStats() const;

	/**
	 * Copie les echantillons de latence reception -> application au modele (ms).
	 * Permet d'agreger plusieurs protocoles (moyenne et p99 sur l'ensemble des echantillons).
	 */
	void GetApplyLatencySamples(TArray<float>& Out) const;

	/** Nombre de trames appliquees au modele. */
	uint64 GetAppliedFrameCount() const { return AppliedFrames.load(std::memory_order_relaxed); }
	int32 GetJoinedGroupCount() const { return JoinedGroupCount; }

	//~ FRunnable
	virtual bool Init() override;
	virtual uint32 Run() override;

protected:
	/** Decode un paquet et publie la trame. @return false si le paquet est rejete. */
	virtual bool ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds) = 0;

	/** Socket de reception (pour ArtPollReply cote Art-Net). */
	FSocket* GetSocket() const { return Socket; }

	/** Declare la trame publiee lors du dernier ParsePacket reussi. */
	void NoteFrame(int32 BufferIndex, const uint8* Slots, int32 Count)
	{
		LastFrameIndex = BufferIndex;
		LastFrameSlots = Slots;
		LastFrameCount = Count;
	}

	FScenoDmxBuffer& Buffer;

private:
	FFrameCallback FrameCallback;
	int32 LastFrameIndex = INDEX_NONE;
	const uint8* LastFrameSlots = nullptr;
	int32 LastFrameCount = 0;

	/** Ring de latence reception -> application (SPSC : un thread de reception par instance). */
	static constexpr int32 ApplyLatencyRingSize = 32768;
	double ApplyLatencyRing[ApplyLatencyRingSize] = {};
	mutable std::atomic<uint32> ApplyLatencyWrite{ 0 };
	mutable std::atomic<uint64> AppliedFrames{ 0 };

	void PushApplyLatency(double Milliseconds);
	EScenoDmxProtocol Protocol;
	int32 Port;
	int32 JoinedGroupCount = 0;

	FSocket* Socket = nullptr;
	FRunnableThread* Thread = nullptr;

	/** Tampon de reception prealloue (paquet DMX max ~ 638 octets, marge large). */
	static constexpr int32 ReceiveBufferSize = 2048;
	uint8 ReceiveBuffer[ReceiveBufferSize] = {};

	mutable std::atomic<uint64> Packets{ 0 };
	mutable std::atomic<uint64> Bytes{ 0 };
	mutable std::atomic<uint64> MalformedPackets{ 0 };
	mutable std::atomic<double> BusySeconds{ 0.0 };
	mutable std::atomic<double> WallSeconds{ 0.0 };
	mutable std::atomic<bool> bStopRequested{ false };
};
