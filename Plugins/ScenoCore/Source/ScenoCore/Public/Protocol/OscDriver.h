// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Protocol/IScenoProtocolDriver.h"

#include <atomic>

class FSocket;
class FRunnableThread;

/** Argument OSC decode. */
struct FScenoOscArgument
{
	enum class EType : uint8
	{
		Int,
		Float,
		String,
	};

	EType Type = EType::Float;
	int32 IntValue = 0;
	float FloatValue = 0.f;
	FString StringValue;
};

/** Message OSC decode (ou contenu dans un bundle). */
struct FScenoOscMessage
{
	FString Address;
	FString TypeTag;
	TArray<FScenoOscArgument> Arguments;

	/** Premier argument numerique (0 si absent). */
	float GetNumericValue() const;
};

/**
 * Parseur OSC 1.0.
 *
 * Gere les messages simples (`/adresse ,f 0.5`) et les bundles (`#bundle` + timetag + taille +
 * elements). Toute taille incoherente, chaine non terminee ou type inconnu fait echouer le
 * decodage : les paquets malformes sont rejetes sans exception.
 */
class SCENOCORE_API FScenoOscParser
{
public:
	static constexpr int32 MaxMessageSize = 4096;
	static constexpr int32 MaxBundleDepth = 4;

	/** Decode un paquet (message ou bundle). @return false si le paquet est invalide. */
	static bool Parse(const uint8* Data, int32 Size, TArray<FScenoOscMessage>& Out);

	/** Construit un message `/adresse ,f <valeur>` (tests, banc de mesure). */
	static int32 BuildMessage(uint8* Out, int32 Capacity, const TCHAR* Address, float Value);

	/** Construit un message `/adresse ,s <texte>` (tests). */
	static int32 BuildStringMessage(uint8* Out, int32 Capacity, const TCHAR* Address, const TCHAR* Text);

	/** Construit un bundle contenant un message. */
	static int32 BuildBundle(uint8* Out, int32 Capacity, const uint8* MessageData, int32 MessageSize, uint64 Timetag = 1);

	static bool IsBundle(const uint8* Data, int32 Size);

private:
	static bool ParseOne(const uint8* Data, int32 Size, TArray<FScenoOscMessage>& Out, int32 Depth);
	static FString ReadOscString(const uint8* Data, int32 Size, int32& Offset);
	static int32 PaddedLength(int32 Length) { return (Length + 3) & ~3; }
};

/**
 * Driver OSC de reference : socket UDP, thread de reception dedie, mapping adresse -> attribut
 * interne, envoi (feedback) sur le meme socket.
 *
 * Les messages sont diffuses depuis le thread de reception (OnMessage) : c'est ce qui permet de
 * mesurer une application < 5 ms, independante de la cadence d'image.
 */
class SCENOCORE_API FScenoOscDriver : public IScenoProtocolDriver
{
public:
	static constexpr int32 DefaultPort = 9000;

	virtual ~FScenoOscDriver() override;

	//~ IScenoProtocolDriver
	virtual FName GetProtocolId() const override { return FName(TEXT("OSC")); }
	virtual FString GetVersion() const override { return TEXT("1.0"); }
	virtual TArray<FScenoCapability> GetCapabilities() const override;
	virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) override;
	virtual void Stop() override;
	virtual bool IsRunning() const override;
	virtual EScenoDriverState GetState() const override { return State; }
	virtual void Send(const FScenoMessage& Message) override;
	virtual FScenoProtocolMessageEvent& OnMessage() override { return MessageEvent; }
	virtual uint64 GetMessageCount() const override { return MessageCount.load(std::memory_order_relaxed); }
	virtual float GetLastDispatchLatencyMs() const override { return LastDispatchMs.load(std::memory_order_relaxed); }

	/** Table de mapping adresse OSC -> attribut interne. */
	void AddMapping(const FString& OscAddress, FName Attribute);
	FName ResolveAttribute(const FString& OscAddress) const;

	/** Messages rejetes (malformes ou trop grands). */
	uint64 GetRejectedPackets() const { return RejectedPackets.load(std::memory_order_relaxed); }

	/** Incremente le compteur de rejets (thread de reception). */
	void NoteRejectedPacket() { RejectedPackets.fetch_add(1, std::memory_order_relaxed); }

	/** p99 de la latence reception -> dispatch (ms). */
	float GetP99DispatchLatencyMs() const;

	/** Appele depuis le thread de reception pour chaque message decode. */
	void DispatchMessage(const FScenoOscMessage& OscMessage, double ReceiveSeconds);

	FSocket* GetSocket() const { return Socket; }

private:
	friend class FOscReceiveThread;

	FScenoProtocolMessageEvent MessageEvent;
	TMap<FString, FName> Mapping;

	FSocket* Socket = nullptr;
	FRunnableThread* Thread = nullptr;
	class FOscReceiveThread* Runnable = nullptr;

	EScenoDriverState State = EScenoDriverState::Created;

	/** Cible d'envoi (feedback). */
	FString SendAddress = TEXT("127.0.0.1");
	int32 SendPort = 0;

	mutable std::atomic<uint64> MessageCount{ 0 };
	mutable std::atomic<uint64> RejectedPackets{ 0 };
	mutable std::atomic<float> LastDispatchMs{ 0.f };

	/** Ring de latence reception -> dispatch. */
	static constexpr int32 LatencyRingSize = 4096;
	float LatencyRing[LatencyRingSize] = {};
	std::atomic<uint32> LatencyWrite{ 0 };

	void PushDispatchLatency(double Milliseconds);
};
