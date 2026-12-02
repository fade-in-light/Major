// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include <atomic>

class UTexture2D;

/**
 * Triple buffer sans verrou entre le thread de reception video et le game thread.
 *
 * Le producteur ecrit dans un emplacement libre puis publie l'index ; le consommateur
 * echange l'index publie contre -1 et le libere apres usage. Le producteur n'ecrit jamais
 * l'emplacement en cours de lecture : une frame qui deborderait est ignoree (comptee) plutot
 * que de provoquer une dechirure.
 */
class SCENOCORE_API FScenoVideoBufferCore
{
public:
	static constexpr int32 NumSlots = 3;

	void Configure(int32 InWidth, int32 InHeight, int32 InBytesPerPixel);

	int32 GetWidth() const { return Width; }
	int32 GetHeight() const { return Height; }
	int32 GetBytesPerPixel() const { return BytesPerPixel; }
	int32 GetNumBytes() const { return Width * Height * BytesPerPixel; }
	int32 GetBytesPerRow() const { return Width * BytesPerPixel; }

	/** Emplacement libre pour ecrire une frame (nullptr si les trois sont occupes). */
	uint8* AcquireWriteBuffer();

	/** Emplacement en cours d'ecriture (valide apres AcquireWriteBuffer). */
	int32 GetWriteSlotIndex() const { return WriteSlot; }

	/** Publie le tampon reserve par AcquireWriteBuffer. */
	void Publish();

	/** Derniere frame publiee (nullptr si aucune). OutSlot doit etre rendu par ReleaseReadBuffer. */
	const uint8* AcquireReadBuffer(int32& OutSlot);

	void ReleaseReadBuffer(int32 InSlot);

	uint64 GetPushedFrames() const { return Pushed.load(std::memory_order_relaxed); }
	uint64 GetDroppedFrames() const { return Dropped.load(std::memory_order_relaxed); }
	uint64 GetConsumedFrames() const { return Consumed.load(std::memory_order_relaxed); }
	/** Frames publiees jamais lues avant la suivante. */
	uint64 GetOverwrittenFrames() const { return Overwritten.load(std::memory_order_relaxed); }

	void ResetCounters();

private:
	TArray<TArray<uint8>> Slots;
	int32 Width = 0;
	int32 Height = 0;
	int32 BytesPerPixel = 4;
	int32 WriteSlot = 0;

	std::atomic<int32> Latest{ -1 };
	std::atomic<int32> Reading{ -1 };
	std::atomic<uint64> Pushed{ 0 };
	std::atomic<uint64> Dropped{ 0 };
	std::atomic<uint64> Consumed{ 0 };
	std::atomic<uint64> Overwritten{ 0 };
};

/**
 * Puits video : triple buffer + texture dynamique mise a jour sur le thread de rendu.
 *
 * PushFrame() est appele depuis le thread de reception, FlushToTexture() depuis le game
 * thread (une fois par image). La copie vers la texture passe par `UpdateTextureRegions` :
 * le transfert GPU est fait par le thread de rendu, le game thread ne bloque pas.
 */
class SCENOCORE_API FScenoVideoSink
{
public:
	FScenoVideoSink();
	~FScenoVideoSink();

	FScenoVideoSink(const FScenoVideoSink&) = delete;
	FScenoVideoSink& operator=(const FScenoVideoSink&) = delete;

	/** (Re)cree la texture a la resolution demandee (game thread). */
	bool SetFormat(int32 InWidth, int32 InHeight);

	int32 GetWidth() const { return Buffer.GetWidth(); }
	int32 GetHeight() const { return Buffer.GetHeight(); }
	UTexture2D* GetTexture() const { return Texture; }

	/** Copie une frame BGRA (thread producteur). @return false si la frame a ete ignoree. */
	bool PushFrame(const uint8* Bgra, int32 InWidth, int32 InHeight, double SourceSeconds);

	/** Publie la frame la plus recente dans la texture (game thread). */
	bool FlushToTexture();

	/** Copie la derniere frame recue en memoire CPU (game thread, pour le mapping). */
	bool CopyLatestFrame(TArray<uint8>& OutBgra, int32& OutWidth, int32& OutHeight);

	uint64 GetPushedFrames() const { return Buffer.GetPushedFrames(); }
	uint64 GetDroppedFrames() const { return Buffer.GetDroppedFrames(); }
	uint64 GetConsumedFrames() const { return Buffer.GetConsumedFrames(); }
	uint64 GetOverwrittenFrames() const { return Buffer.GetOverwrittenFrames(); }
	uint64 GetSkippedUploads() const { return SkippedUploads.load(std::memory_order_relaxed); }

	/** Source -> texture : derniere latence et moyenne (ms). */
	float GetLastLatencyMs() const { return LastLatencyMs; }
	float GetMeanLatencyMs() const;

private:
	struct FUploadSlot
	{
		uint8* Data = nullptr;
		std::atomic<bool> bBusy{ false };
	};

	void EnsureUploadSlots();
	void ReleaseUploadSlots();

	FScenoVideoBufferCore Buffer;
	UTexture2D* Texture = nullptr;

	FUploadSlot UploadSlots[2];
	int32 NextUploadSlot = 0;

	/** Horodatage source de la frame publiee, par emplacement du triple buffer. */
	double SlotSourceSeconds[FScenoVideoBufferCore::NumSlots] = {};

	float LastLatencyMs = 0.f;
	double LatencySumMs = 0.0;
	uint64 LatencyCount = 0;

	std::atomic<uint64> SkippedUploads{ 0 };
};

/** Utilitaires d'image BGRA des bancs video. */
namespace ScenoVideoFrames
{
	SCENOCORE_API bool SaveBmp(const FString& Path, const uint8* Bgra, int32 Width, int32 Height);

	/** Mire de test BGRA (damier + degrades + reperes de coin), commune a la source synthetique et au banc de mapping. */
	SCENOCORE_API void BuildTestPattern(uint8* Bgra, int32 Width, int32 Height);
}
