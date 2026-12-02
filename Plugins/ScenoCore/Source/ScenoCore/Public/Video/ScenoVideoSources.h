// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "Video/ScenoVideoBuffer.h"

#include <atomic>

class FRunnableThread;

/**
 * Source video : NDI, Spout ou generateur de test.
 *
 * Toutes les sources poussent leurs frames dans le meme puits (`FScenoVideoSink`) : triple
 * buffer sans verrou cote reception, puis `UpdateTextureRegions` vers la texture sur le
 * thread de rendu. Le mapping de l'etape 10 consomme indifferemment l'une ou l'autre.
 */
class SCENOCORE_API IScenoVideoSource
{
public:
	virtual ~IScenoVideoSource() {}

	virtual FName GetName() const = 0;
	/** Etat lisible : backend present ou non, resolution, derniere erreur. */
	virtual FString GetStatus() const = 0;
	/** Vrai si le backend peut effectivement recevoir (SDK compile et runtime present). */
	virtual bool IsAvailable() const = 0;

	virtual bool Start(FString& OutError) = 0;
	virtual void Stop() = 0;

	virtual FScenoVideoSink& GetSink() = 0;
};

/**
 * Reception NDI.
 *
 * L'integration repose sur le SDK NDI (`Processing.NDI.Lib`), qui n'est pas installe sur la
 * machine de developpement : `bSdkCompiled` est donc faux et la reception est inactive. La
 * decouverte verifie neanmoins la presence du runtime et le signale, et le puits
 * (`FScenoVideoSink`) est deja celui utilise par le chemin mesure.
 */
class SCENOCORE_API FScenoNdiReceiver : public IScenoVideoSource
{
public:
	/** Passe a vrai quand le module est compile avec Processing.NDI.Lib.h. */
	static constexpr bool bSdkCompiled = false;
	static constexpr int32 DefaultWidth = 1920;
	static constexpr int32 DefaultHeight = 1080;

	FScenoNdiReceiver();
	virtual ~FScenoNdiReceiver() override;

	/** Cherche le runtime NDI installe (chemin retourne dans OutRuntimePath). */
	bool Discover(FString& OutRuntimePath);
	FString GetRuntimePath() const { return RuntimePath; }

	//~ IScenoVideoSource
	virtual FName GetName() const override { return TEXT("NDI"); }
	virtual FString GetStatus() const override;
	virtual bool IsAvailable() const override;
	virtual bool Start(FString& OutError) override;
	virtual void Stop() override;
	virtual FScenoVideoSink& GetSink() override { return Sink; }

private:
	FScenoVideoSink Sink;
	FString RuntimePath;
	bool bRunning = false;
};

/**
 * Reception Spout (partage de texture DX11/DX12 sur la meme machine).
 *
 * Meme situation que NDI : le SDK Spout n'est pas installe (`bSdkCompiled` faux). La
 * detection verifie la presence de `SpoutDX.dll` / de la bibliotheque Spout.
 */
class SCENOCORE_API FScenoSpoutReceiver : public IScenoVideoSource
{
public:
	static constexpr bool bSdkCompiled = false;
	static constexpr int32 DefaultWidth = 1920;
	static constexpr int32 DefaultHeight = 1080;

	FScenoSpoutReceiver();
	virtual ~FScenoSpoutReceiver() override;

	bool Discover(FString& OutRuntimePath);
	FString GetRuntimePath() const { return RuntimePath; }

	//~ IScenoVideoSource
	virtual FName GetName() const override { return TEXT("SPOUT"); }
	virtual FString GetStatus() const override;
	virtual bool IsAvailable() const override;
	virtual bool Start(FString& OutError) override;
	virtual void Stop() override;
	virtual FScenoVideoSink& GetSink() override { return Sink; }

private:
	FScenoVideoSink Sink;
	FString RuntimePath;
	bool bRunning = false;
};

/**
 * Generateur de test 1080p60.
 *
 * Produit des frames BGRA a la cadence demandee dans le meme puits que NDI/Spout : c'est ce
 * chemin qui est mesure (`Sceno.MeasureVideo`), pas une simulation du protocole.
 */
class SCENOCORE_API FScenoSyntheticVideoSource : public IScenoVideoSource, public FRunnable
{
public:
	FScenoSyntheticVideoSource(int32 InWidth, int32 InHeight, float InHz);
	virtual ~FScenoSyntheticVideoSource() override;

	//~ IScenoVideoSource
	virtual FName GetName() const override { return TEXT("SYNTHETIC"); }
	virtual FString GetStatus() const override;
	virtual bool IsAvailable() const override { return true; }
	virtual bool Start(FString& OutError) override;
	virtual void Stop() override;
	virtual FScenoVideoSink& GetSink() override { return Sink; }

	uint64 GetGeneratedFrames() const { return GeneratedFrames.load(std::memory_order_relaxed); }
	/** Cout CPU de la generation d'une frame (ms, moyenne). */
	float GetMeanGenerateMs() const;
	/** Fraction du temps passe a generer (0..1). */
	float GetCpuFraction() const;

	//~ FRunnable
	virtual bool Init() override;
	virtual uint32 Run() override;

private:
	void BuildBasePattern();

	FScenoVideoSink Sink;
	/** Motif immuable, copie de reference pour effacer la barre precedente. */
	TArray<uint8> BasePattern;
	TArray<uint8> Frame;
	int32 Width = 1920;
	int32 Height = 1080;
	float Hz = 60.f;

	FRunnableThread* Thread = nullptr;
	std::atomic<bool> bStopRequested{ false };
	std::atomic<bool> bStopped{ false };
	std::atomic<uint64> GeneratedFrames{ 0 };
	std::atomic<double> BusySeconds{ 0.0 };
	std::atomic<double> WallSeconds{ 0.0 };
};
