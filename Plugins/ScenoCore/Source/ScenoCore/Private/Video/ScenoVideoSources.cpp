// Copyright Epic Games, Inc. All Rights Reserved.

#include "Video/ScenoVideoSources.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/RunnableThread.h"
#include "Tracking/ScenoTrackingLog.h"

namespace
{
	/** Emplacements usuels des runtimes (verifies, pas supposes). */
	const TCHAR* const NdiRuntimeCandidates[] =
	{
		TEXT("C:/Program Files/NDI/NDI 6 Runtime/Processing.NDI.Lib.x64.dll"),
		TEXT("C:/Program Files/NDI/NDI 5 Runtime/Processing.NDI.Lib.x64.dll"),
		TEXT("C:/Program Files/NewTek/NDI 5 Runtime/Processing.NDI.Lib.x64.dll"),
		TEXT("C:/Program Files/NDI/NDI 4 Runtime/Processing.NDI.Lib.x64.dll"),
	};

	const TCHAR* const SpoutRuntimeCandidates[] =
	{
		TEXT("C:/Program Files/Spout/SpoutDX.dll"),
		TEXT("C:/Windows/System32/SpoutDX.dll"),
		TEXT("C:/Windows/System32/SpoutLibrary.dll"),
	};

	FString FindFirstExisting(const TCHAR* const* Candidates, int32 Count)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (IFileManager::Get().FileExists(Candidates[Index]))
			{
				return FString(Candidates[Index]);
			}
		}
		return FString();
	}
}

FScenoNdiReceiver::FScenoNdiReceiver()
{
	Discover(RuntimePath);
}

FScenoNdiReceiver::~FScenoNdiReceiver()
{
	Stop();
}

bool FScenoNdiReceiver::Discover(FString& OutRuntimePath)
{
	OutRuntimePath = FindFirstExisting(NdiRuntimeCandidates, UE_ARRAY_COUNT(NdiRuntimeCandidates));
	return !OutRuntimePath.IsEmpty();
}

FString FScenoNdiReceiver::GetStatus() const
{
	if (!IsAvailable())
	{
		return FString::Printf(TEXT("NDI inactif : SDK non compile%s"),
			RuntimePath.IsEmpty()
				? TEXT(", runtime absent de la machine")
				: *FString::Printf(TEXT(", runtime present (%s)"), *RuntimePath));
	}
	return TEXT("NDI actif");
}

bool FScenoNdiReceiver::IsAvailable() const
{
	return bSdkCompiled;
}

bool FScenoNdiReceiver::Start(FString& OutError)
{
	if (!IsAvailable())
	{
		OutError = FString::Printf(TEXT("SDK NDI absent : %s"), *GetStatus());
		return false;
	}

	bRunning = true;
	return true;
}

void FScenoNdiReceiver::Stop()
{
	bRunning = false;
}

FScenoSpoutReceiver::FScenoSpoutReceiver()
{
	Discover(RuntimePath);
}

FScenoSpoutReceiver::~FScenoSpoutReceiver()
{
	Stop();
}

bool FScenoSpoutReceiver::Discover(FString& OutRuntimePath)
{
	OutRuntimePath = FindFirstExisting(SpoutRuntimeCandidates, UE_ARRAY_COUNT(SpoutRuntimeCandidates));
	return !OutRuntimePath.IsEmpty();
}

FString FScenoSpoutReceiver::GetStatus() const
{
	if (!IsAvailable())
	{
		return FString::Printf(TEXT("Spout inactif : SDK non compile%s"),
			RuntimePath.IsEmpty()
				? TEXT(", bibliotheque absente")
				: *FString::Printf(TEXT(", bibliotheque presente (%s)"), *RuntimePath));
	}
	return TEXT("Spout actif");
}

bool FScenoSpoutReceiver::IsAvailable() const
{
	return bSdkCompiled;
}

bool FScenoSpoutReceiver::Start(FString& OutError)
{
	if (!IsAvailable())
	{
		OutError = FString::Printf(TEXT("SDK Spout absent : %s"), *GetStatus());
		return false;
	}

	bRunning = true;
	return true;
}

void FScenoSpoutReceiver::Stop()
{
	bRunning = false;
}

FScenoSyntheticVideoSource::FScenoSyntheticVideoSource(int32 InWidth, int32 InHeight, float InHz)
	: Width(InWidth > 0 ? InWidth : 1920)
	, Height(InHeight > 0 ? InHeight : 1080)
	, Hz(InHz > 0.f ? InHz : 60.f)
{
}

FScenoSyntheticVideoSource::~FScenoSyntheticVideoSource()
{
	Stop();
}

void FScenoSyntheticVideoSource::BuildBasePattern()
{
	Frame.SetNumUninitialized(Width * Height * 4);
	BasePattern.SetNumUninitialized(Frame.Num());

	ScenoVideoFrames::BuildTestPattern(Frame.GetData(), Width, Height);
	FMemory::Memcpy(BasePattern.GetData(), Frame.GetData(), Frame.Num());
}

bool FScenoSyntheticVideoSource::Start(FString& OutError)
{
	if (Thread != nullptr)
	{
		return true;
	}

	if (!Sink.SetFormat(Width, Height))
	{
		OutError = TEXT("creation de la texture de sortie impossible");
		return false;
	}

	BuildBasePattern();
	bStopped.store(false, std::memory_order_relaxed);
	bStopRequested.store(false, std::memory_order_relaxed);
	GeneratedFrames.store(0, std::memory_order_relaxed);
	BusySeconds.store(0.0, std::memory_order_relaxed);
	WallSeconds.store(0.0, std::memory_order_relaxed);

	Thread = FRunnableThread::Create(this, TEXT("ScenoSyntheticVideo"), 0, TPri_Normal);
	if (Thread == nullptr)
	{
		OutError = TEXT("creation du thread video impossible");
		return false;
	}

	UE_LOG(LogScenoVideo, Log, TEXT("[ScenoVideo] Source synthetique %dx%d a %.0f Hz demarree."), Width, Height, Hz);
	return true;
}

void FScenoSyntheticVideoSource::Stop()
{
	if (bStopped.exchange(true, std::memory_order_acq_rel))
	{
		return;
	}

	bStopRequested.store(true, std::memory_order_relaxed);

	if (Thread != nullptr)
	{
		Thread->Kill(true);
		delete Thread;
		Thread = nullptr;
	}
}

FString FScenoSyntheticVideoSource::GetStatus() const
{
	return FString::Printf(TEXT("Synthetique %dx%d %.0f Hz, %llu frames generees"),
		Width, Height, Hz, static_cast<unsigned long long>(GeneratedFrames.load(std::memory_order_relaxed)));
}

float FScenoSyntheticVideoSource::GetMeanGenerateMs() const
{
	const uint64 Frames = GeneratedFrames.load(std::memory_order_relaxed);
	const double Busy = BusySeconds.load(std::memory_order_relaxed);
	return Frames > 0 ? static_cast<float>(Busy * 1000.0 / Frames) : 0.f;
}

float FScenoSyntheticVideoSource::GetCpuFraction() const
{
	const double Wall = WallSeconds.load(std::memory_order_relaxed);
	const double Busy = BusySeconds.load(std::memory_order_relaxed);
	return (Wall > 0.0 && Busy > 0.0) ? static_cast<float>(FMath::Clamp(Busy / Wall, 0.0, 1.0)) : 0.f;
}

bool FScenoSyntheticVideoSource::Init()
{
	return Frame.Num() > 0;
}

uint32 FScenoSyntheticVideoSource::Run()
{
	if (Frame.Num() == 0)
	{
		return 1;
	}

	const double LoopStart = FPlatformTime::Seconds();
	const double FrameSeconds = 1.0 / static_cast<double>(Hz);
	double NextFrameSeconds = LoopStart;
	double Busy = 0.0;
	uint64 FrameIndex = 0;

	const int32 BarWidth = FMath::Max(8, Width / 24);
	int32 PreviousBarX = 0;

	while (!bStopRequested.load(std::memory_order_relaxed))
	{
		const double StartSeconds = FPlatformTime::Seconds();

		const int32 BarX = static_cast<int32>((FrameIndex * 11) % FMath::Max(1, Width - BarWidth));

		// La barre precedente est restauree depuis le motif immuable, puis la nouvelle est tracee.
		if (PreviousBarX != BarX)
		{
			const int32 BarBytes = BarWidth * 4;
			for (int32 Y = 0; Y < Height; ++Y)
			{
				const int32 RowOffset = Y * Width * 4;
				FMemory::Memcpy(Frame.GetData() + RowOffset + PreviousBarX * 4,
					BasePattern.GetData() + RowOffset + PreviousBarX * 4, BarBytes);
			}
		}

		for (int32 Y = 0; Y < Height; ++Y)
		{
			uint8* Row = Frame.GetData() + Y * Width * 4;
			for (int32 X = BarX; X < BarX + BarWidth; ++X)
			{
				Row[X * 4 + 0] = 255;
				Row[X * 4 + 1] = 255;
				Row[X * 4 + 2] = 255;
				Row[X * 4 + 3] = 255;
			}
		}

		Sink.PushFrame(Frame.GetData(), Width, Height, StartSeconds);

		GeneratedFrames.fetch_add(1, std::memory_order_relaxed);
		++FrameIndex;
		PreviousBarX = BarX;

		Busy += FPlatformTime::Seconds() - StartSeconds;

		NextFrameSeconds += FrameSeconds;
		const double Now = FPlatformTime::Seconds();
		if (NextFrameSeconds > Now)
		{
			FPlatformProcess::Sleep(static_cast<float>(NextFrameSeconds - Now));
		}
		else if (Now - NextFrameSeconds > 0.25)
		{
			// Retard important : on recale la cadence au lieu de rattraper en rafale.
			NextFrameSeconds = Now;
		}

		BusySeconds.store(Busy, std::memory_order_relaxed);
		WallSeconds.store(FPlatformTime::Seconds() - LoopStart, std::memory_order_relaxed);
	}

	return 0;
}
