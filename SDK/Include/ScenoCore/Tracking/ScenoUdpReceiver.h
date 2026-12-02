// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"

#include <atomic>

class FSocket;
class FRunnableThread;

/**
 * Reception UDP minimale pour le tracking.
 *
 * Un socket non bloquant par flux et un thread dedie qui remonte chaque datagramme brut.
 * La boucle ne journalise pas et n'alloue pas : le decodage est fait par l'appelant dans son
 * propre tampon prealloue. Le socket est ecoute en unicast et en broadcast (127.0.0.1 pour
 * le simulateur, interface reseau pour un vrai tracker).
 */
class SCENOCORE_API FScenoUdpReceiver : public FRunnable
{
public:
	/** Appele depuis le thread de reception, avec l'horodatage de reception. */
	using FDatagramCallback = TFunction<void(const uint8* Data, int32 Size, double ReceiveSeconds)>;

	FScenoUdpReceiver(FName InName, int32 InPort);
	virtual ~FScenoUdpReceiver() override;

	FScenoUdpReceiver(const FScenoUdpReceiver&) = delete;
	FScenoUdpReceiver& operator=(const FScenoUdpReceiver&) = delete;

	void SetDatagramCallback(FDatagramCallback InCallback) { Callback = MoveTemp(InCallback); }

	/** Ouvre le socket et demarre le thread. */
	bool Start(FString& OutError);

	//~ FRunnable
	virtual void Stop() override;

	bool IsRunning() const { return Thread != nullptr; }
	FName GetName() const { return Name; }
	int32 GetPort() const { return Port; }

	uint64 GetPackets() const { return Packets.load(std::memory_order_relaxed); }
	uint64 GetBytes() const { return Bytes.load(std::memory_order_relaxed); }
	uint64 GetMalformedPackets() const { return MalformedPackets.load(std::memory_order_relaxed); }
	/** Fraction du temps passe dans la boucle (attente socket exclue, 0..1). */
	float GetCpuFraction() const;

	/** Signale un datagramme recu mais non decodable (appele par l'appelant). */
	void NoteMalformed() { MalformedPackets.fetch_add(1, std::memory_order_relaxed); }

	//~ FRunnable
	virtual bool Init() override;
	virtual uint32 Run() override;

private:
	static constexpr int32 ReceiveBufferSize = 65536;

	FName Name;
	int32 Port = 0;
	FDatagramCallback Callback;

	FSocket* Socket = nullptr;
	FRunnableThread* Thread = nullptr;

	uint8 ReceiveBuffer[ReceiveBufferSize] = {};

	mutable std::atomic<uint64> Packets{ 0 };
	mutable std::atomic<uint64> Bytes{ 0 };
	mutable std::atomic<uint64> MalformedPackets{ 0 };
	mutable std::atomic<double> BusySeconds{ 0.0 };
	mutable std::atomic<double> WallSeconds{ 0.0 };
	mutable std::atomic<bool> bStopRequested{ false };
	/** Garde de reentrance de Stop(). */
	std::atomic<bool> bStopped{ false };
};
